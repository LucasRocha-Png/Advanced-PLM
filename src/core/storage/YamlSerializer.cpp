#include "core/storage/YamlSerializer.h"
#include "core/model/ArtifactSchema.h"

#include <QCryptographicHash>
#include <QSet>
#include <cmath>
#include <yaml-cpp/yaml.h>

namespace plm {
namespace {

std::string toStd(const QString& s) {
    return s.toUtf8().toStdString();
}

QString fromStd(const std::string& s) {
    return QString::fromUtf8(s.data(), static_cast<qsizetype>(s.size()));
}

QString readStr(const YAML::Node& node, const char* key, const QString& def = {}) {
    if (!node || !node[key] || node[key].IsNull()) return def;
    try {
        return fromStd(node[key].as<std::string>());
    } catch (...) {
        return def;
    }
}

int readInt(const YAML::Node& node, const char* key, int def = 0) {
    if (!node || !node[key] || node[key].IsNull()) return def;
    try {
        return node[key].as<int>();
    } catch (...) {
        return def;
    }
}

qint64 readInt64(const YAML::Node& node, const char* key, qint64 def = 0) {
    if (!node || !node[key] || node[key].IsNull()) return def;
    try {
        return node[key].as<qint64>();
    } catch (...) {
        return def;
    }
}

double readDouble(const YAML::Node& node, const char* key, double def = 0.0) {
    if (!node || !node[key] || node[key].IsNull()) return def;
    try {
        return node[key].as<double>();
    } catch (...) {
        return def;
    }
}

bool readBool(const YAML::Node& node, const char* key, bool def = false) {
    if (!node || !node[key] || node[key].IsNull()) return def;
    try {
        return node[key].as<bool>();
    } catch (...) {
        return def;
    }
}

QStringList readStrList(const YAML::Node& node, const char* key) {
    QStringList out;
    if (!node || !node[key] || !node[key].IsSequence()) return out;
    for (const auto& el : node[key]) {
        if (!el.IsNull()) {
            try { out.append(fromStd(el.as<std::string>())); } catch (...) {}
        }
    }
    return out;
}

void emitStr(YAML::Emitter& out, const char* key, const QString& val) {
    out << YAML::Key << key << YAML::Value << toStd(val);
}

void emitStrList(YAML::Emitter& out, const char* key, const QStringList& list) {
    out << YAML::Key << key << YAML::Value << YAML::BeginSeq;
    for (const QString& item : list) {
        out << toStd(item);
    }
    out << YAML::EndSeq;
}

void emitLinks(YAML::Emitter& out, const QList<ArtifactLink>& links) {
    out << YAML::Key << "links" << YAML::Value << YAML::BeginSeq;
    for (const auto& l : links) {
        out << YAML::BeginMap;
        emitStr(out, "target", l.targetId);
        emitStr(out, "relation", l.relation);
        emitStr(out, "target_version", l.targetVersion);
        emitStr(out, "target_hash", l.targetHash);
        if (!l.suspectClearedAt.isEmpty()) emitStr(out, "suspect_cleared_at", l.suspectClearedAt);
        if (!l.suspectClearedBy.isEmpty()) emitStr(out, "suspect_cleared_by", l.suspectClearedBy);
        out << YAML::EndMap;
    }
    out << YAML::EndSeq;
}

QList<ArtifactLink> readLinks(const YAML::Node& root) {
    QList<ArtifactLink> out;
    if (!root["links"] || !root["links"].IsSequence()) return out;
    for (const auto& n : root["links"]) {
        ArtifactLink l;
        l.targetId = readStr(n, "target");
        l.relation = readStr(n, "relation", QStringLiteral("relates_to"));
        l.targetVersion = readStr(n, "target_version");
        l.targetHash = readStr(n, "target_hash");
        l.suspectClearedAt = readStr(n, "suspect_cleared_at");
        l.suspectClearedBy = readStr(n, "suspect_cleared_by");
        if (!l.targetId.isEmpty()) out.append(l);
    }
    return out;
}

void emitAttachments(YAML::Emitter& out, const QList<AttachmentRef>& atts) {
    out << YAML::Key << "attachments" << YAML::Value << YAML::BeginSeq;
    for (const auto& a : atts) {
        out << YAML::BeginMap;
        emitStr(out, "id", a.id);
        emitStr(out, "name", a.name);
        emitStr(out, "mode", a.mode);
        emitStr(out, "path", a.path);
        emitStr(out, "sha256", a.sha256);
        out << YAML::Key << "size_bytes" << YAML::Value << a.sizeBytes;
        emitStr(out, "description", a.description);
        emitStr(out, "added_at", a.addedAt);
        out << YAML::EndMap;
    }
    out << YAML::EndSeq;
}

QList<AttachmentRef> readAttachments(const YAML::Node& root) {
    QList<AttachmentRef> out;
    if (!root["attachments"] || !root["attachments"].IsSequence()) return out;
    for (const auto& n : root["attachments"]) {
        AttachmentRef a;
        a.id = readStr(n, "id");
        a.name = readStr(n, "name");
        a.mode = readStr(n, "mode", QStringLiteral("managed"));
        a.path = readStr(n, "path");
        a.sha256 = readStr(n, "sha256");
        a.sizeBytes = readInt64(n, "size_bytes", 0);
        a.description = readStr(n, "description");
        a.addedAt = readStr(n, "added_at");
        if (!a.path.isEmpty()) out.append(a);
    }
    return out;
}

void emitComments(YAML::Emitter& out, const QList<CommentEntry>& comments) {
    out << YAML::Key << "comments" << YAML::Value << YAML::BeginSeq;
    for (const auto& c : comments) {
        out << YAML::BeginMap;
        emitStr(out, "author", c.author);
        emitStr(out, "timestamp", c.timestamp);
        emitStr(out, "body", c.body);
        out << YAML::EndMap;
    }
    out << YAML::EndSeq;
}

QList<CommentEntry> readComments(const YAML::Node& root) {
    QList<CommentEntry> out;
    if (!root["comments"] || !root["comments"].IsSequence()) return out;
    for (const auto& n : root["comments"]) {
        CommentEntry c;
        c.author = readStr(n, "author");
        c.timestamp = readStr(n, "timestamp");
        c.body = readStr(n, "body");
        out.append(c);
    }
    return out;
}

void emitIntMap(YAML::Emitter& out, const char* key, const QMap<int, QString>& map) {
    out << YAML::Key << key << YAML::Value << YAML::BeginMap;
    for (auto it = map.cbegin(); it != map.cend(); ++it) {
        out << YAML::Key << it.key() << YAML::Value << toStd(it.value());
    }
    out << YAML::EndMap;
}

QMap<int, QString> readIntMap(const YAML::Node& root, const char* key) {
    QMap<int, QString> out;
    if (!root[key] || !root[key].IsMap()) return out;
    for (auto it = root[key].begin(); it != root[key].end(); ++it) {
        try {
            out.insert(it->first.as<int>(), fromStd(it->second.as<std::string>()));
        } catch (...) {}
    }
    return out;
}

void emitStrMap(YAML::Emitter& out, const char* key, const QMap<QString, QString>& map) {
    out << YAML::Key << key << YAML::Value << YAML::BeginMap;
    for (auto it = map.cbegin(); it != map.cend(); ++it) {
        out << YAML::Key << toStd(it.key()) << YAML::Value << toStd(it.value());
    }
    out << YAML::EndMap;
}

QMap<QString, QString> readStrMap(const YAML::Node& root, const char* key) {
    QMap<QString, QString> out;
    if (!root[key] || !root[key].IsMap()) return out;
    for (auto it = root[key].begin(); it != root[key].end(); ++it) {
        try {
            out.insert(fromStd(it->first.as<std::string>()), fromStd(it->second.as<std::string>()));
        } catch (...) {}
    }
    return out;
}

QString finishEmitter(YAML::Emitter& out) {
    return QString::fromUtf8(out.c_str()) + QLatin1Char('\n');
}

void setError(QString* errorOut, const QString& msg) {
    if (errorOut) *errorOut = msg;
}

std::optional<YAML::Node> loadYamlMap(const QString& yaml, QString* errorOut) {
    try {
        YAML::Node n = YAML::Load(toStd(yaml));
        if (!n || !n.IsMap()) {
            setError(errorOut, QStringLiteral("YAML root is not a mapping"));
            return std::nullopt;
        }
        return n;
    } catch (const YAML::Exception& ex) {
        setError(errorOut, QString::fromUtf8(ex.what()));
        return std::nullopt;
    } catch (const std::exception& ex) {
        setError(errorOut, QString::fromUtf8(ex.what()));
        return std::nullopt;
    } catch (...) {
        setError(errorOut, QStringLiteral("Unknown YAML parse error"));
        return std::nullopt;
    }
}

} // namespace

// ---------------------------------------------------------------------------
// ProjectConfig
// ---------------------------------------------------------------------------
QString YamlSerializer::toYaml(const ProjectConfig& cfg) {
    YAML::Emitter out;
    out.SetIndent(2);
    out << YAML::BeginMap;
    emitStr(out, "id", cfg.id);
    emitStr(out, "name", cfg.name);
    emitStr(out, "prefix", cfg.prefix);
    emitStr(out, "description", cfg.description);
    emitStr(out, "template", cfg.templateName);
    out << YAML::Key << "inherits" << YAML::Value << cfg.inherits;
    emitStrList(out, "disciplines", cfg.disciplines);
    emitStrList(out, "subsystems", cfg.subsystems);
    emitStrList(out, "program_increments", cfg.programIncrements);
    emitStrList(out, "sprints", cfg.sprints);
    emitStrList(out, "work_item_statuses", cfg.workItemStatuses);
    emitIntMap(out, "fmea_severity_scale", cfg.fmeaSeverityScale);
    emitIntMap(out, "fmea_occurrence_scale", cfg.fmeaOccurrenceScale);
    emitIntMap(out, "fmea_detection_scale", cfg.fmeaDetectionScale);
    emitStrMap(out, "custom_defaults", cfg.customDefaults);
    out << YAML::EndMap;
    return finishEmitter(out);
}

std::optional<ProjectConfig> YamlSerializer::projectConfigFromYaml(const QString& yaml, QString* errorOut) {
    const auto rootOpt = loadYamlMap(yaml, errorOut);
    if (!rootOpt) return std::nullopt;
    try {
        const YAML::Node& n = *rootOpt;
        ProjectConfig cfg;
        cfg.id = readStr(n, "id");
        cfg.name = readStr(n, "name");
        cfg.prefix = readStr(n, "prefix");
        cfg.description = readStr(n, "description");
        cfg.templateName = readStr(n, "template", QStringLiteral("generic"));
        cfg.inherits = readBool(n, "inherits", true);
        cfg.disciplines = readStrList(n, "disciplines");
        cfg.subsystems = readStrList(n, "subsystems");
        cfg.programIncrements = readStrList(n, "program_increments");
        cfg.sprints = readStrList(n, "sprints");
        cfg.workItemStatuses = readStrList(n, "work_item_statuses");
        cfg.fmeaSeverityScale = readIntMap(n, "fmea_severity_scale");
        cfg.fmeaOccurrenceScale = readIntMap(n, "fmea_occurrence_scale");
        cfg.fmeaDetectionScale = readIntMap(n, "fmea_detection_scale");
        cfg.customDefaults = readStrMap(n, "custom_defaults");
        return cfg;
    } catch (const YAML::Exception& ex) {
        setError(errorOut, QString::fromUtf8(ex.what()));
        return std::nullopt;
    } catch (const std::exception& ex) {
        setError(errorOut, QString::fromUtf8(ex.what()));
        return std::nullopt;
    } catch (...) {
        setError(errorOut, QStringLiteral("Unknown YAML parse error"));
        return std::nullopt;
    }
}

// ---------------------------------------------------------------------------
// DashboardConfig (dashboard.yaml — ImGui-style split tree + IBM ELM widgets)
// ---------------------------------------------------------------------------
namespace {

void emitVariant(YAML::Emitter& out, const QVariant& val) {
    if (!val.isValid() || val.isNull()) {
        out << YAML::Null;
        return;
    }
    switch (val.typeId()) {
    case QMetaType::Bool:
        out << val.toBool();
        break;
    case QMetaType::Int:
    case QMetaType::LongLong:
        out << val.toLongLong();
        break;
    case QMetaType::Double:
    case QMetaType::Float:
        out << val.toDouble();
        break;
    case QMetaType::QStringList: {
        out << YAML::BeginSeq;
        for (const QString& s : val.toStringList()) {
            out << toStd(s);
        }
        out << YAML::EndSeq;
        break;
    }
    case QMetaType::QVariantList: {
        out << YAML::BeginSeq;
        for (const QVariant& item : val.toList()) {
            emitVariant(out, item);
        }
        out << YAML::EndSeq;
        break;
    }
    case QMetaType::QVariantMap: {
        out << YAML::BeginMap;
        const QVariantMap map = val.toMap();
        for (auto it = map.constBegin(); it != map.constEnd(); ++it) {
            out << YAML::Key << toStd(it.key()) << YAML::Value;
            emitVariant(out, it.value());
        }
        out << YAML::EndMap;
        break;
    }
    default: {
        const QString s = val.toString();
        if (s.contains(QLatin1Char('\n'))) {
            out << YAML::Literal << toStd(s);
        } else {
            out << toStd(s);
        }
        break;
    }
    }
}

QVariant readVariant(const YAML::Node& node) {
    if (!node || node.IsNull()) return {};
    if (node.IsMap()) {
        QVariantMap map;
        for (const auto& kv : node) {
            try {
                const QString k = fromStd(kv.first.as<std::string>());
                map.insert(k, readVariant(kv.second));
            } catch (...) {}
        }
        return map;
    }
    if (node.IsSequence()) {
        QVariantList list;
        for (const auto& el : node) {
            list.append(readVariant(el));
        }
        return list;
    }
    if (node.IsScalar()) {
        const std::string raw = node.Scalar();
        const std::string tag = node.Tag();
        if (tag == "!") {
            return fromStd(raw);
        }
        if (raw == "true" || raw == "True" || raw == "TRUE") return true;
        if (raw == "false" || raw == "False" || raw == "FALSE") return false;
        bool okInt = false;
        const QString qs = fromStd(raw);
        const qlonglong iv = qs.toLongLong(&okInt);
        if (okInt && qs == QString::number(iv)) return iv;
        bool okDbl = false;
        const double dv = qs.toDouble(&okDbl);
        if (okDbl && (qs.contains(QLatin1Char('.')) || qs.contains(QLatin1Char('e')) || qs.contains(QLatin1Char('E')))) {
            return dv;
        }
        return qs;
    }
    return {};
}

} // namespace

QString YamlSerializer::toYaml(const DashboardConfig& dashboard) {
    YAML::Emitter out;
    out.SetIndent(2);
    out << YAML::BeginMap;
    out << YAML::Key << "schema_version" << YAML::Value << dashboard.schemaVersion;
    out << YAML::Key << "inherit_from_parent" << YAML::Value << dashboard.inheritFromParent;
    emitStr(out, "active_tab_id", dashboard.activeTabId);
    emitStr(out, "updated_at", dashboard.updatedAt);

    out << YAML::Key << "tabs" << YAML::Value << YAML::BeginSeq;
    for (const auto& tab : dashboard.tabs) {
        out << YAML::BeginMap;
        emitStr(out, "id", tab.tabId);
        emitStr(out, "title", tab.title);
        if (!tab.iconName.isEmpty()) emitStr(out, "icon", tab.iconName);
        emitStr(out, "layout", tabColumnLayoutToString(tab.columnLayout));

        out << YAML::Key << "widgets" << YAML::Value << YAML::BeginSeq;
        for (const auto& w : tab.widgets) {
            out << YAML::BeginMap;
            emitStr(out, "id", w.instanceId);
            emitStr(out, "type", w.typeId);
            if (!w.title.isEmpty()) emitStr(out, "title", w.title);
            out << YAML::Key << "column" << YAML::Value << w.column;
            out << YAML::Key << "order" << YAML::Value << w.order;
            if (w.heightPx > 0) out << YAML::Key << "height_px" << YAML::Value << w.heightPx;
            if (w.collapsed) out << YAML::Key << "collapsed" << YAML::Value << true;
            if (!w.accentTone.isEmpty()) emitStr(out, "accent", w.accentTone);
            if (!w.config.isEmpty()) {
                out << YAML::Key << "config" << YAML::Value;
                emitVariant(out, w.config);
            }
            out << YAML::EndMap;
        }
        out << YAML::EndSeq;
        out << YAML::EndMap;
    }
    out << YAML::EndSeq;
    out << YAML::EndMap;
    return finishEmitter(out);
}

std::optional<DashboardConfig> YamlSerializer::dashboardConfigFromYaml(const QString& yaml, QString* errorOut) {
    const auto rootOpt = loadYamlMap(yaml, errorOut);
    if (!rootOpt) return std::nullopt;
    try {
        const YAML::Node& n = *rootOpt;
        DashboardConfig cfg;
        cfg.schemaVersion = readInt(n, "schema_version", 2);
        if (cfg.schemaVersion < 2) {
            setError(errorOut, QStringLiteral("Unsupported legacy dashboard schema_version < 2"));
            return std::nullopt;
        }
        cfg.inheritFromParent = readBool(n, "inherit_from_parent", false);
        cfg.activeTabId = readStr(n, "active_tab_id");
        cfg.updatedAt = readStr(n, "updated_at");

        if (n["tabs"] && n["tabs"].IsSequence()) {
            for (const auto& tNode : n["tabs"]) {
                if (!tNode.IsMap()) continue;
                DashboardTab tab;
                tab.tabId = readStr(tNode, "id");
                tab.title = readStr(tNode, "title");
                tab.iconName = readStr(tNode, "icon");
                tab.columnLayout = tabColumnLayoutFromString(readStr(tNode, "layout", QStringLiteral("two_left_wide")));
                if (tNode["widgets"] && tNode["widgets"].IsSequence()) {
                    int idx = 0;
                    for (const auto& wNode : tNode["widgets"]) {
                        if (!wNode.IsMap()) continue;
                        DashboardWidgetInstance w;
                        w.instanceId = readStr(wNode, "id");
                        w.typeId = readStr(wNode, "type");
                        w.title = readStr(wNode, "title");
                        w.column = readInt(wNode, "column", 0);
                        w.order = readInt(wNode, "order", idx++);
                        w.heightPx = readInt(wNode, "height_px", readInt(wNode, "min_height_px", 0));
                        w.collapsed = readBool(wNode, "collapsed", false);
                        w.accentTone = readStr(wNode, "accent");
                        if (wNode["config"] && wNode["config"].IsMap()) {
                            w.config = readVariant(wNode["config"]).toMap();
                        }
                        if (!w.instanceId.isEmpty() && !w.typeId.isEmpty()) {
                            tab.widgets.append(w);
                        }
                    }
                }
                cfg.tabs.append(tab);
            }
        }
        return cfg;
    } catch (const YAML::Exception& ex) {
        setError(errorOut, QString::fromUtf8(ex.what()));
        return std::nullopt;
    } catch (const std::exception& ex) {
        setError(errorOut, QString::fromUtf8(ex.what()));
        return std::nullopt;
    } catch (...) {
        setError(errorOut, QStringLiteral("Unknown YAML parse error"));
        return std::nullopt;
    }
}

// ---------------------------------------------------------------------------
// LifecycleConfig & LifecyclePhase
// ---------------------------------------------------------------------------
QString YamlSerializer::toYaml(const LifecycleConfig& cfg) {
    YAML::Emitter out;
    out.SetIndent(2);
    out << YAML::BeginMap;
    out << YAML::Key << "enabled" << YAML::Value << cfg.enabled;
    emitStr(out, "template", cfg.templateName);
    emitStr(out, "current_phase_id", cfg.currentPhaseId);
    emitStr(out, "enforcement_mode",
            cfg.enforcementMode.isEmpty() ? QStringLiteral("advisory") : cfg.enforcementMode);
    out << YAML::EndMap;
    return finishEmitter(out);
}

std::optional<LifecycleConfig> YamlSerializer::lifecycleConfigFromYaml(const QString& yaml, QString* errorOut) {
    const auto rootOpt = loadYamlMap(yaml, errorOut);
    if (!rootOpt) return std::nullopt;
    try {
        const YAML::Node& n = *rootOpt;
        LifecycleConfig cfg;
        cfg.enabled = readBool(n, "enabled", true);
        cfg.templateName = readStr(n, "template", QStringLiteral("nasa_se"));
        cfg.currentPhaseId = readStr(n, "current_phase_id");
        cfg.enforcementMode = readStr(n, "enforcement_mode", QStringLiteral("advisory"));
        if (cfg.enforcementMode.isEmpty()) {
            cfg.enforcementMode = QStringLiteral("advisory");
        }
        return cfg;
    } catch (const YAML::Exception& ex) {
        setError(errorOut, QString::fromUtf8(ex.what()));
        return std::nullopt;
    } catch (const std::exception& ex) {
        setError(errorOut, QString::fromUtf8(ex.what()));
        return std::nullopt;
    } catch (...) {
        setError(errorOut, QStringLiteral("Unknown YAML parse error"));
        return std::nullopt;
    }
}

QString YamlSerializer::toYaml(const LifecyclePhase& p) {
    YAML::Emitter out;
    out.SetIndent(2);
    out << YAML::BeginMap;
    emitStr(out, "id", p.id);
    emitStr(out, "code", p.code);
    emitStr(out, "name", p.name);
    out << YAML::Key << "order" << YAML::Value << p.order;
    emitStr(out, "objective", p.objective);
    emitStr(out, "guidance_notes", p.guidanceNotes);
    emitStrList(out, "recommended_actions", p.recommendedActions);

    out << YAML::Key << "gate_review" << YAML::Value << YAML::BeginMap;
    emitStr(out, "gate_code", p.gateReview.gateCode);
    emitStr(out, "title", p.gateReview.title);
    emitStr(out, "status", p.gateReview.status);
    emitStr(out, "review_date", p.gateReview.reviewDate);
    emitStrList(out, "reviewers", p.gateReview.reviewers);
    emitStr(out, "waiver_notes", p.gateReview.waiverNotes);
    emitStr(out, "minutes_wiki_ref", p.gateReview.minutesWikiRef);
    out << YAML::EndMap;

    out << YAML::Key << "checklist" << YAML::Value << YAML::BeginSeq;
    for (const auto& item : p.checklist) {
        out << YAML::BeginMap;
        emitStr(out, "id", item.id);
        emitStr(out, "category", item.category);
        emitStr(out, "text", item.text);
        out << YAML::Key << "checked" << YAML::Value << item.checked;
        emitStr(out, "owner", item.owner);
        emitStr(out, "notes", item.notes);
        emitStr(out, "evidence_artifact_id", item.evidenceArtifactId);
        out << YAML::EndMap;
    }
    out << YAML::EndSeq;

    out << YAML::Key << "readiness_rules" << YAML::Value << YAML::BeginSeq;
    for (const auto& r : p.readinessRules) {
        out << YAML::BeginMap;
        emitStr(out, "id", r.id);
        emitStr(out, "metric", r.metric);
        emitStr(out, "label", r.label);
        out << YAML::Key << "threshold" << YAML::Value << r.threshold;
        out << YAML::EndMap;
    }
    out << YAML::EndSeq;

    out << YAML::EndMap;
    return finishEmitter(out);
}

std::optional<LifecyclePhase> YamlSerializer::lifecyclePhaseFromYaml(const QString& yaml, QString* errorOut) {
    const auto rootOpt = loadYamlMap(yaml, errorOut);
    if (!rootOpt) return std::nullopt;
    try {
        const YAML::Node& n = *rootOpt;
        LifecyclePhase p;
        p.id = readStr(n, "id");
        p.code = readStr(n, "code");
        p.name = readStr(n, "name");
        p.order = readInt(n, "order", 0);
        p.objective = readStr(n, "objective");
        p.guidanceNotes = readStr(n, "guidance_notes");
        p.recommendedActions = readStrList(n, "recommended_actions");

        if (n["gate_review"] && n["gate_review"].IsMap()) {
            const auto& g = n["gate_review"];
            p.gateReview.gateCode = readStr(g, "gate_code");
            p.gateReview.title = readStr(g, "title");
            p.gateReview.status = readStr(g, "status", QStringLiteral("NotStarted"));
            p.gateReview.reviewDate = readStr(g, "review_date");
            p.gateReview.reviewers = readStrList(g, "reviewers");
            p.gateReview.waiverNotes = readStr(g, "waiver_notes");
            p.gateReview.minutesWikiRef = readStr(g, "minutes_wiki_ref");
        }
        if (n["checklist"] && n["checklist"].IsSequence()) {
            for (const auto& c : n["checklist"]) {
                PhaseChecklistItem item;
                item.id = readStr(c, "id");
                item.category = readStr(c, "category", QStringLiteral("exit"));
                item.text = readStr(c, "text");
                item.checked = readBool(c, "checked", false);
                item.owner = readStr(c, "owner");
                item.notes = readStr(c, "notes");
                item.evidenceArtifactId = readStr(c, "evidence_artifact_id");
                p.checklist.append(item);
            }
        }
        if (n["readiness_rules"] && n["readiness_rules"].IsSequence()) {
            for (const auto& r : n["readiness_rules"]) {
                ReadinessRule rule;
                rule.id = readStr(r, "id");
                rule.metric = readStr(r, "metric");
                rule.label = readStr(r, "label");
                rule.threshold = readInt(r, "threshold", 1);
                p.readinessRules.append(rule);
            }
        }
        return p;
    } catch (const YAML::Exception& ex) {
        setError(errorOut, QString::fromUtf8(ex.what()));
        return std::nullopt;
    } catch (const std::exception& ex) {
        setError(errorOut, QString::fromUtf8(ex.what()));
        return std::nullopt;
    } catch (...) {
        setError(errorOut, QStringLiteral("Unknown YAML parse error"));
        return std::nullopt;
    }
}

// ---------------------------------------------------------------------------
// Milestone & Baseline
// ---------------------------------------------------------------------------
QString YamlSerializer::toYaml(const Milestone& ms) {
    YAML::Emitter out;
    out.SetIndent(2);
    out << YAML::BeginMap;
    emitStr(out, "id", ms.id);
    emitStr(out, "title", ms.title);
    emitStr(out, "phase_id", ms.phaseId);
    emitStr(out, "gate_code", ms.gateCode);
    emitStr(out, "milestone_type", ms.milestoneType.isEmpty() ? QStringLiteral("Gate") : ms.milestoneType);
    emitStr(out, "target_date", ms.targetDate);
    emitStr(out, "status", ms.status);
    emitStr(out, "owner", ms.owner);
    emitStr(out, "description", ms.description);
    if (!ms.tags.isEmpty()) emitStrList(out, "tags", ms.tags);
    emitStr(out, "created_at", ms.createdAt);
    emitStr(out, "updated_at", ms.updatedAt);
    out << YAML::EndMap;
    return finishEmitter(out);
}

std::optional<Milestone> YamlSerializer::milestoneFromYaml(const QString& yaml, QString* errorOut) {
    const auto rootOpt = loadYamlMap(yaml, errorOut);
    if (!rootOpt) return std::nullopt;
    try {
        const YAML::Node& n = *rootOpt;
        Milestone ms;
        ms.id = readStr(n, "id");
        ms.title = readStr(n, "title");
        ms.phaseId = readStr(n, "phase_id");
        ms.gateCode = readStr(n, "gate_code");
        ms.milestoneType = readStr(n, "milestone_type", QStringLiteral("Gate"));
        if (ms.milestoneType.isEmpty()) ms.milestoneType = QStringLiteral("Gate");
        ms.targetDate = readStr(n, "target_date");
        ms.status = readStr(n, "status", QStringLiteral("Planned"));
        ms.owner = readStr(n, "owner");
        ms.description = readStr(n, "description");
        ms.tags = readStrList(n, "tags");
        ms.createdAt = readStr(n, "created_at");
        ms.updatedAt = readStr(n, "updated_at");
        return ms;
    } catch (const YAML::Exception& ex) {
        setError(errorOut, QString::fromUtf8(ex.what()));
        return std::nullopt;
    } catch (const std::exception& ex) {
        setError(errorOut, QString::fromUtf8(ex.what()));
        return std::nullopt;
    } catch (...) {
        setError(errorOut, QStringLiteral("Unknown YAML parse error"));
        return std::nullopt;
    }
}

QString YamlSerializer::toYaml(const Sprint& sp) {
    YAML::Emitter out;
    out.SetIndent(2);
    out << YAML::BeginMap;
    emitStr(out, "id", sp.id);
    emitStr(out, "name", sp.name);
    emitStr(out, "goal", sp.goal);
    emitStr(out, "start_date", sp.startDate);
    emitStr(out, "end_date", sp.endDate);
    emitStr(out, "status", sp.status);
    out << YAML::Key << "capacity_hours" << YAML::Value << sp.capacityHours;
    if (!sp.phaseId.isEmpty()) emitStr(out, "phase_id", sp.phaseId);
    if (!sp.milestoneId.isEmpty()) emitStr(out, "milestone_id", sp.milestoneId);
    emitStr(out, "created_at", sp.createdAt);
    emitStr(out, "updated_at", sp.updatedAt);
    if (!sp.tags.isEmpty()) emitStrList(out, "tags", sp.tags);
    if (!sp.links.isEmpty()) emitLinks(out, sp.links);
    out << YAML::EndMap;
    return finishEmitter(out);
}

std::optional<Sprint> YamlSerializer::sprintFromYaml(const QString& yaml, QString* errorOut) {
    const auto rootOpt = loadYamlMap(yaml, errorOut);
    if (!rootOpt) return std::nullopt;
    try {
        const YAML::Node& n = *rootOpt;
        Sprint sp;
        sp.id = readStr(n, "id");
        sp.name = readStr(n, "name");
        sp.goal = readStr(n, "goal");
        sp.startDate = readStr(n, "start_date");
        sp.endDate = readStr(n, "end_date");
        sp.status = readStr(n, "status", QStringLiteral("Planned"));
        sp.capacityHours = readDouble(n, "capacity_hours", 40.0);
        sp.phaseId = readStr(n, "phase_id");
        sp.milestoneId = readStr(n, "milestone_id");
        sp.createdAt = readStr(n, "created_at");
        sp.updatedAt = readStr(n, "updated_at");
        sp.tags = readStrList(n, "tags");
        sp.links = readLinks(n);
        return sp;
    } catch (const YAML::Exception& ex) {
        setError(errorOut, QString::fromUtf8(ex.what()));
        return std::nullopt;
    } catch (const std::exception& ex) {
        setError(errorOut, QString::fromUtf8(ex.what()));
        return std::nullopt;
    } catch (...) {
        setError(errorOut, QStringLiteral("Unknown YAML parse error"));
        return std::nullopt;
    }
}

QString YamlSerializer::toYaml(const Baseline& bl) {
    YAML::Emitter out;
    out.SetIndent(2);
    out << YAML::BeginMap;
    emitStr(out, "id", bl.id);
    emitStr(out, "name", bl.name);
    emitStr(out, "description", bl.description);
    emitStr(out, "created_at", bl.createdAt);
    emitStr(out, "created_by", bl.createdBy);
    emitStr(out, "phase_id", bl.phaseId);
    emitStr(out, "milestone_id", bl.milestoneId);
    out << YAML::Key << "entries" << YAML::Value << YAML::BeginSeq;
    for (const auto& e : bl.entries) {
        out << YAML::BeginMap;
        emitStr(out, "artifact_id", e.artifactId);
        emitStr(out, "project_path", e.projectPath);
        emitStr(out, "artifact_type", e.artifactType);
        emitStr(out, "title", e.title);
        emitStr(out, "version", e.version);
        emitStr(out, "status", e.status);
        emitStr(out, "content_sha256", e.contentSha256);
        if (!e.priority.isEmpty()) emitStr(out, "priority", e.priority);
        if (!e.owner.isEmpty()) emitStr(out, "owner", e.owner);
        if (e.linkCount > 0) out << YAML::Key << "link_count" << YAML::Value << e.linkCount;
        out << YAML::EndMap;
    }
    out << YAML::EndSeq;
    out << YAML::EndMap;
    return finishEmitter(out);
}

std::optional<Baseline> YamlSerializer::baselineFromYaml(const QString& yaml, QString* errorOut) {
    const auto rootOpt = loadYamlMap(yaml, errorOut);
    if (!rootOpt) return std::nullopt;
    try {
        const YAML::Node& n = *rootOpt;
        Baseline bl;
        bl.id = readStr(n, "id");
        bl.name = readStr(n, "name");
        bl.description = readStr(n, "description");
        bl.createdAt = readStr(n, "created_at");
        bl.createdBy = readStr(n, "created_by");
        bl.phaseId = readStr(n, "phase_id");
        bl.milestoneId = readStr(n, "milestone_id");
        if (n["entries"] && n["entries"].IsSequence()) {
            for (const auto& en : n["entries"]) {
                BaselineEntry e;
                e.artifactId = readStr(en, "artifact_id");
                e.projectPath = readStr(en, "project_path");
                e.artifactType = readStr(en, "artifact_type");
                e.title = readStr(en, "title");
                e.version = readStr(en, "version");
                e.status = readStr(en, "status");
                e.contentSha256 = readStr(en, "content_sha256");
                e.priority = readStr(en, "priority");
                e.owner = readStr(en, "owner");
                e.linkCount = readInt(en, "link_count", 0);
                bl.entries.append(e);
            }
        }
        return bl;
    } catch (const YAML::Exception& ex) {
        setError(errorOut, QString::fromUtf8(ex.what()));
        return std::nullopt;
    } catch (const std::exception& ex) {
        setError(errorOut, QString::fromUtf8(ex.what()));
        return std::nullopt;
    } catch (...) {
        setError(errorOut, QStringLiteral("Unknown YAML parse error"));
        return std::nullopt;
    }
}

// ---------------------------------------------------------------------------
// WorkItem
// ---------------------------------------------------------------------------
QString YamlSerializer::toYaml(const WorkItem& w) {
    YAML::Emitter out;
    out.SetIndent(2);
    out << YAML::BeginMap;
    emitStr(out, "id", w.id);
    emitStr(out, "type", w.workItemType);
    emitStr(out, "summary", w.summary);
    emitStr(out, "parent_id", w.parentId);
    emitStr(out, "phase_id", w.phaseId);
    emitStr(out, "milestone_id", w.milestoneId);
    emitStr(out, "version", w.version);

    emitStr(out, "discipline", w.discipline);
    emitStr(out, "subsystem", w.subsystem);
    emitStr(out, "filed_against", w.filedAgainst);
    emitStr(out, "found_in", w.foundIn);

    emitStr(out, "status", w.status);
    emitStr(out, "resolution", w.resolution);
    emitStr(out, "priority", w.priority);
    emitStr(out, "severity", w.severity);

    emitStr(out, "pi", w.pi);
    emitStr(out, "sprint", w.sprint);
    emitStr(out, "target_release", w.targetRelease);
    out << YAML::Key << "story_points" << YAML::Value << w.storyPoints;
    out << YAML::Key << "wsjf" << YAML::Value << YAML::BeginMap
        << YAML::Key << "business_value" << YAML::Value << w.wsjf.businessValue
        << YAML::Key << "time_criticality" << YAML::Value << w.wsjf.timeCriticality
        << YAML::Key << "risk_reduction" << YAML::Value << w.wsjf.riskReduction
        << YAML::Key << "job_size" << YAML::Value << w.wsjf.jobSize
        << YAML::EndMap;

    emitStr(out, "owner", w.owner);
    emitStr(out, "creator", w.creator);
    emitStrList(out, "reviewers", w.reviewers);
    out << YAML::Key << "estimated_hours" << YAML::Value << w.estimatedHours;
    out << YAML::Key << "spent_hours" << YAML::Value << w.spentHours;
    out << YAML::Key << "remaining_hours" << YAML::Value << w.remainingHours;
    out << YAML::Key << "percent_complete" << YAML::Value << w.percentComplete;
    emitStr(out, "start_date", w.startDate);
    emitStr(out, "due_date", w.dueDate);
    emitStr(out, "created_at", w.createdAt);
    emitStr(out, "updated_at", w.updatedAt);

    emitStr(out, "description", w.description);
    out << YAML::Key << "acceptance_criteria" << YAML::Value << YAML::BeginSeq;
    for (const auto& ac : w.acceptanceCriteria) {
        out << YAML::BeginMap;
        emitStr(out, "text", ac.text);
        out << YAML::Key << "done" << YAML::Value << ac.done;
        out << YAML::EndMap;
    }
    out << YAML::EndSeq;
    emitStr(out, "technical_notes", w.technicalNotes);
    emitStr(out, "steps_to_reproduce", w.stepsToReproduce);
    emitStr(out, "environment", w.environment);
    emitStr(out, "root_cause", w.rootCause);
    emitStr(out, "corrective_action", w.correctiveAction);

    // Type-specific structured engineering fields (emitted only when populated)
    auto emitOptStr = [&](const char* k, const QString& v) {
        if (!v.isEmpty()) emitStr(out, k, v);
    };
    emitOptStr("sponsor", w.sponsor);
    emitOptStr("business_case", w.businessCase);
    emitOptStr("scope_boundaries", w.scopeBoundaries);
    emitOptStr("budget_estimate", w.budgetEstimate);
    emitOptStr("benefit_hypothesis", w.benefitHypothesis);
    emitOptStr("target_stakeholders", w.targetStakeholders);
    emitOptStr("user_role", w.userRole);
    emitOptStr("user_benefit", w.userBenefit);
    emitOptStr("activity_type", w.activityType);
    emitOptStr("deliverable", w.deliverable);
    emitOptStr("detection_phase", w.detectionPhase);
    emitOptStr("reproducibility", w.reproducibility);
    emitOptStr("workaround", w.workaround);
    emitOptStr("change_order_kind", w.changeOrderKind);
    emitOptStr("change_class", w.changeClass);
    emitOptStr("change_urgency", w.changeUrgency);
    emitOptStr("affected_baseline", w.affectedBaseline);
    emitOptStr("affected_items", w.affectedItems);
    emitOptStr("proposed_solution", w.proposedSolution);
    emitOptStr("technical_impact", w.technicalImpact);
    emitOptStr("cost_impact", w.costImpact);
    emitOptStr("schedule_impact", w.scheduleImpact);
    emitOptStr("ccb_decision", w.ccbDecision);
    emitOptStr("ccb_decision_date", w.ccbDecisionDate);
    emitOptStr("ccb_notes", w.ccbNotes);

    emitStrList(out, "tags", w.tags);
    emitStrMap(out, "custom_fields", w.customFields);
    emitComments(out, w.comments);
    emitLinks(out, w.links);
    emitAttachments(out, w.attachments);
    out << YAML::EndMap;
    return finishEmitter(out);
}

std::optional<WorkItem> YamlSerializer::workItemFromYaml(const QString& yaml, QString* errorOut) {
    const auto rootOpt = loadYamlMap(yaml, errorOut);
    if (!rootOpt) return std::nullopt;
    try {
        const YAML::Node& n = *rootOpt;
        WorkItem w;
        w.id = readStr(n, "id");
        w.workItemType = readStr(n, "type", QStringLiteral("Task"));
        w.summary = readStr(n, "summary");
        w.parentId = readStr(n, "parent_id");
        w.phaseId = readStr(n, "phase_id");
        w.milestoneId = readStr(n, "milestone_id");
        w.version = readStr(n, "version", QStringLiteral("1.0"));

        w.discipline = readStr(n, "discipline", QStringLiteral("System"));
        w.subsystem = readStr(n, "subsystem");
        w.filedAgainst = readStr(n, "filed_against");
        w.foundIn = readStr(n, "found_in");

        w.status = readStr(n, "status", QStringLiteral("New"));
        w.resolution = readStr(n, "resolution", QStringLiteral("Unresolved"));
        w.priority = readStr(n, "priority", QStringLiteral("P3-Medium"));
        w.severity = readStr(n, "severity", QStringLiteral("Major"));

        w.pi = readStr(n, "pi");
        w.sprint = readStr(n, "sprint");
        w.targetRelease = readStr(n, "target_release");
        w.storyPoints = readInt(n, "story_points", 0);
        if (n["wsjf"] && n["wsjf"].IsMap()) {
            const auto& ws = n["wsjf"];
            w.wsjf.businessValue = readInt(ws, "business_value", 1);
            w.wsjf.timeCriticality = readInt(ws, "time_criticality", 1);
            w.wsjf.riskReduction = readInt(ws, "risk_reduction", 1);
            w.wsjf.jobSize = readInt(ws, "job_size", 1);
        }

        w.owner = readStr(n, "owner");
        w.creator = readStr(n, "creator");
        w.reviewers = readStrList(n, "reviewers");
        w.estimatedHours = readDouble(n, "estimated_hours", 0.0);
        w.spentHours = readDouble(n, "spent_hours", 0.0);
        w.remainingHours = readDouble(n, "remaining_hours", 0.0);
        w.percentComplete = readInt(n, "percent_complete", 0);
        w.startDate = readStr(n, "start_date");
        w.dueDate = readStr(n, "due_date");
        w.createdAt = readStr(n, "created_at");
        w.updatedAt = readStr(n, "updated_at");

        w.description = readStr(n, "description");
        if (n["acceptance_criteria"] && n["acceptance_criteria"].IsSequence()) {
            for (const auto& ac : n["acceptance_criteria"]) {
                AcceptanceCriterion c;
                c.text = readStr(ac, "text");
                c.done = readBool(ac, "done", false);
                w.acceptanceCriteria.append(c);
            }
        }
        w.technicalNotes = readStr(n, "technical_notes");
        w.stepsToReproduce = readStr(n, "steps_to_reproduce");
        w.environment = readStr(n, "environment");
        w.rootCause = readStr(n, "root_cause");
        w.correctiveAction = readStr(n, "corrective_action");

        w.sponsor = readStr(n, "sponsor");
        w.businessCase = readStr(n, "business_case");
        w.scopeBoundaries = readStr(n, "scope_boundaries");
        w.budgetEstimate = readStr(n, "budget_estimate");
        w.benefitHypothesis = readStr(n, "benefit_hypothesis");
        w.targetStakeholders = readStr(n, "target_stakeholders");
        w.userRole = readStr(n, "user_role");
        w.userBenefit = readStr(n, "user_benefit");
        w.activityType = readStr(n, "activity_type");
        w.deliverable = readStr(n, "deliverable");
        w.detectionPhase = readStr(n, "detection_phase");
        w.reproducibility = readStr(n, "reproducibility");
        w.workaround = readStr(n, "workaround");
        w.changeOrderKind = readStr(n, "change_order_kind", QStringLiteral("ECR"));
        if (w.changeOrderKind.isEmpty()) w.changeOrderKind = QStringLiteral("ECR");
        w.changeClass = readStr(n, "change_class");
        w.changeUrgency = readStr(n, "change_urgency");
        w.affectedBaseline = readStr(n, "affected_baseline");
        w.affectedItems = readStr(n, "affected_items");
        w.proposedSolution = readStr(n, "proposed_solution");
        w.technicalImpact = readStr(n, "technical_impact");
        w.costImpact = readStr(n, "cost_impact");
        w.scheduleImpact = readStr(n, "schedule_impact");
        w.ccbDecision = readStr(n, "ccb_decision");
        w.ccbDecisionDate = readStr(n, "ccb_decision_date");
        w.ccbNotes = readStr(n, "ccb_notes");

        w.tags = readStrList(n, "tags");
        w.customFields = readStrMap(n, "custom_fields");
        w.comments = readComments(n);
        w.links = readLinks(n);
        w.attachments = readAttachments(n);
        return w;
    } catch (const YAML::Exception& ex) {
        setError(errorOut, QString::fromUtf8(ex.what()));
        return std::nullopt;
    } catch (const std::exception& ex) {
        setError(errorOut, QString::fromUtf8(ex.what()));
        return std::nullopt;
    } catch (...) {
        setError(errorOut, QStringLiteral("Unknown YAML parse error"));
        return std::nullopt;
    }
}

// ---------------------------------------------------------------------------
// Requirements
// ---------------------------------------------------------------------------
QString YamlSerializer::toYaml(const RequirementSpec& s) {
    YAML::Emitter out;
    out.SetIndent(2);
    out << YAML::BeginMap;
    emitStr(out, "id", s.id);
    emitStr(out, "parent_spec_id", s.parentSpecId);
    emitStr(out, "title", s.title);
    emitStr(out, "doc_type", s.docType);
    emitStr(out, "owner", s.owner);
    emitStr(out, "version", s.version);
    emitStr(out, "description", s.description);
    emitStr(out, "created_at", s.createdAt);
    emitStr(out, "updated_at", s.updatedAt);
    out << YAML::EndMap;
    return finishEmitter(out);
}

std::optional<RequirementSpec> YamlSerializer::requirementSpecFromYaml(const QString& yaml, QString* errorOut) {
    const auto rootOpt = loadYamlMap(yaml, errorOut);
    if (!rootOpt) return std::nullopt;
    try {
        const YAML::Node& n = *rootOpt;
        RequirementSpec s;
        s.id = readStr(n, "id");
        s.parentSpecId = readStr(n, "parent_spec_id");
        s.title = readStr(n, "title");
        s.docType = readStr(n, "doc_type", QStringLiteral("SyRS"));
        s.owner = readStr(n, "owner");
        s.version = readStr(n, "version", QStringLiteral("1.0"));
        s.description = readStr(n, "description");
        s.createdAt = readStr(n, "created_at");
        s.updatedAt = readStr(n, "updated_at");
        return s;
    } catch (const YAML::Exception& ex) {
        setError(errorOut, QString::fromUtf8(ex.what()));
        return std::nullopt;
    } catch (const std::exception& ex) {
        setError(errorOut, QString::fromUtf8(ex.what()));
        return std::nullopt;
    } catch (...) {
        setError(errorOut, QStringLiteral("Unknown YAML parse error"));
        return std::nullopt;
    }
}

QString YamlSerializer::toYaml(const Requirement& r) {
    YAML::Emitter out;
    out.SetIndent(2);
    out << YAML::BeginMap;
    emitStr(out, "id", r.id);
    emitStr(out, "spec_id", r.specId);
    if (!r.specLevel.isEmpty()) {
        emitStr(out, "spec_level", r.specLevel);
    }
    if (!r.parentReqId.isEmpty()) {
        emitStr(out, "parent_req_id", r.parentReqId);
    }
    if (!r.itemKind.isEmpty() && r.itemKind != QLatin1String("Requirement")) {
        emitStr(out, "item_kind", r.itemKind);
    }
    emitStr(out, "title", r.title);
    emitStr(out, "version", r.version);
    emitStr(out, "baseline", r.baseline);
    emitStr(out, "status", r.status);
    emitStr(out, "req_type", r.reqType);
    emitStr(out, "discipline", r.discipline);
    emitStr(out, "subsystem", r.subsystem);
    emitStr(out, "priority", r.priority);
    emitStr(out, "risk_level", r.riskLevel);
    emitStr(out, "safety_level", r.safetyLevel);
    emitStr(out, "statement", r.statement);
    emitStr(out, "rationale", r.rationale);
    emitStr(out, "assumptions", r.assumptions);
    emitStr(out, "source_reference", r.sourceReference);
    out << YAML::Key << "acceptance_threshold" << YAML::Value << YAML::BeginMap;
    emitStr(out, "target", r.acceptanceThreshold.target);
    emitStr(out, "tolerance", r.acceptanceThreshold.tolerance);
    emitStr(out, "unit", r.acceptanceThreshold.unit);
    out << YAML::EndMap;
    emitStrList(out, "verification_methods", r.verificationMethods);
    emitStr(out, "owner", r.owner);
    emitStr(out, "approver", r.approver);
    emitStr(out, "approved_at", r.approvedAt);
    emitStr(out, "created_at", r.createdAt);
    emitStr(out, "updated_at", r.updatedAt);
    emitStrList(out, "tags", r.tags);
    if (!r.typeFields.isEmpty()) emitStrMap(out, "type_fields", r.typeFields);
    emitComments(out, r.comments);
    emitLinks(out, r.links);
    emitAttachments(out, r.attachments);
    out << YAML::EndMap;
    return finishEmitter(out);
}

std::optional<Requirement> YamlSerializer::requirementFromYaml(const QString& yaml, QString* errorOut) {
    const auto rootOpt = loadYamlMap(yaml, errorOut);
    if (!rootOpt) return std::nullopt;
    try {
        const YAML::Node& n = *rootOpt;
        Requirement r;
        r.id = readStr(n, "id");
        r.specId = readStr(n, "spec_id");
        r.specLevel = readStr(n, "spec_level");
        r.parentReqId = readStr(n, "parent_req_id");
        r.itemKind = readStr(n, "item_kind", QStringLiteral("Requirement"));
        r.title = readStr(n, "title");
        r.version = readStr(n, "version", QStringLiteral("1.0"));
        r.baseline = readStr(n, "baseline");
        r.status = readStr(n, "status", QStringLiteral("Draft"));
        r.reqType = readStr(n, "req_type", QStringLiteral("Functional"));
        r.discipline = readStr(n, "discipline", QStringLiteral("System"));
        r.subsystem = readStr(n, "subsystem");
        r.priority = readStr(n, "priority", QStringLiteral("Must"));
        r.riskLevel = readStr(n, "risk_level", QStringLiteral("Medium"));
        r.safetyLevel = readStr(n, "safety_level", QStringLiteral("N/A"));
        r.statement = readStr(n, "statement");
        r.rationale = readStr(n, "rationale");
        r.assumptions = readStr(n, "assumptions");
        r.sourceReference = readStr(n, "source_reference");
        if (n["acceptance_threshold"] && n["acceptance_threshold"].IsMap()) {
            const auto& th = n["acceptance_threshold"];
            r.acceptanceThreshold.target = readStr(th, "target");
            r.acceptanceThreshold.tolerance = readStr(th, "tolerance");
            r.acceptanceThreshold.unit = readStr(th, "unit");
        }
        r.verificationMethods = readStrList(n, "verification_methods");
        if (r.verificationMethods.isEmpty()) r.verificationMethods = {QStringLiteral("Test")};
        r.owner = readStr(n, "owner");
        r.approver = readStr(n, "approver");
        r.approvedAt = readStr(n, "approved_at");
        r.createdAt = readStr(n, "created_at");
        r.updatedAt = readStr(n, "updated_at");
        r.tags = readStrList(n, "tags");
        r.typeFields = readStrMap(n, "type_fields");
        r.comments = readComments(n);
        r.links = readLinks(n);
        r.attachments = readAttachments(n);
        return r;
    } catch (const YAML::Exception& ex) {
        setError(errorOut, QString::fromUtf8(ex.what()));
        return std::nullopt;
    } catch (const std::exception& ex) {
        setError(errorOut, QString::fromUtf8(ex.what()));
        return std::nullopt;
    } catch (...) {
        setError(errorOut, QStringLiteral("Unknown YAML parse error"));
        return std::nullopt;
    }
}

// ---------------------------------------------------------------------------
// Tests
// ---------------------------------------------------------------------------
QString YamlSerializer::toYaml(const TestSuite& s) {
    YAML::Emitter out;
    out.SetIndent(2);
    out << YAML::BeginMap;
    emitStr(out, "id", s.id);
    emitStr(out, "parent_suite_id", s.parentSuiteId);
    emitStr(out, "title", s.title);
    emitStr(out, "discipline", s.discipline);
    emitStr(out, "scope", s.scope);
    emitStr(out, "owner", s.owner);
    emitStr(out, "version", s.version);
    emitStr(out, "created_at", s.createdAt);
    emitStr(out, "updated_at", s.updatedAt);
    out << YAML::EndMap;
    return finishEmitter(out);
}

std::optional<TestSuite> YamlSerializer::testSuiteFromYaml(const QString& yaml, QString* errorOut) {
    const auto rootOpt = loadYamlMap(yaml, errorOut);
    if (!rootOpt) return std::nullopt;
    try {
        const YAML::Node& n = *rootOpt;
        TestSuite s;
        s.id = readStr(n, "id");
        s.parentSuiteId = readStr(n, "parent_suite_id");
        s.title = readStr(n, "title");
        s.discipline = readStr(n, "discipline", QStringLiteral("System"));
        s.scope = readStr(n, "scope");
        s.owner = readStr(n, "owner");
        s.version = readStr(n, "version", QStringLiteral("1.0"));
        s.createdAt = readStr(n, "created_at");
        s.updatedAt = readStr(n, "updated_at");
        return s;
    } catch (const YAML::Exception& ex) {
        setError(errorOut, QString::fromUtf8(ex.what()));
        return std::nullopt;
    } catch (const std::exception& ex) {
        setError(errorOut, QString::fromUtf8(ex.what()));
        return std::nullopt;
    } catch (...) {
        setError(errorOut, QStringLiteral("Unknown YAML parse error"));
        return std::nullopt;
    }
}

QString YamlSerializer::toYaml(const TestCase& tc) {
    YAML::Emitter out;
    out.SetIndent(2);
    out << YAML::BeginMap;
    emitStr(out, "id", tc.id);
    emitStr(out, "suite_id", tc.suiteId);
    emitStr(out, "title", tc.title);
    emitStr(out, "version", tc.version);
    emitStr(out, "status", tc.status);
    emitStr(out, "importance", tc.importance);
    emitStr(out, "test_level", tc.testLevel);
    emitStr(out, "execution_type", tc.executionType);
    emitStr(out, "discipline", tc.discipline);
    emitStr(out, "subsystem", tc.subsystem);
    emitStr(out, "preconditions", tc.preconditions);
    emitStrList(out, "test_equipment", tc.testEquipment);
    emitStr(out, "environmental_conditions", tc.environmentalConditions);
    out << YAML::Key << "estimated_duration_min" << YAML::Value << tc.estimatedDurationMin;
    emitStr(out, "postconditions", tc.postconditions);
    out << YAML::Key << "steps" << YAML::Value << YAML::BeginSeq;
    for (const auto& st : tc.steps) {
        out << YAML::BeginMap;
        out << YAML::Key << "step_number" << YAML::Value << st.stepNumber;
        emitStr(out, "action", st.action);
        emitStr(out, "test_data", st.testData);
        emitStr(out, "expected_result", st.expectedResult);
        out << YAML::EndMap;
    }
    out << YAML::EndSeq;
    emitStr(out, "owner", tc.owner);
    emitStr(out, "created_at", tc.createdAt);
    emitStr(out, "updated_at", tc.updatedAt);
    emitStrList(out, "tags", tc.tags);
    if (!tc.typeFields.isEmpty()) emitStrMap(out, "type_fields", tc.typeFields);
    emitLinks(out, tc.links);
    emitAttachments(out, tc.attachments);
    out << YAML::EndMap;
    return finishEmitter(out);
}

std::optional<TestCase> YamlSerializer::testCaseFromYaml(const QString& yaml, QString* errorOut) {
    const auto rootOpt = loadYamlMap(yaml, errorOut);
    if (!rootOpt) return std::nullopt;
    try {
        const YAML::Node& n = *rootOpt;
        TestCase tc;
        tc.id = readStr(n, "id");
        tc.suiteId = readStr(n, "suite_id");
        tc.title = readStr(n, "title");
        tc.version = readStr(n, "version", QStringLiteral("1.0"));
        tc.status = readStr(n, "status", QStringLiteral("Draft"));
        tc.importance = readStr(n, "importance", QStringLiteral("Medium"));
        tc.testLevel = readStr(n, "test_level", QStringLiteral("System"));
        tc.executionType = readStr(n, "execution_type", QStringLiteral("Manual"));
        tc.discipline = readStr(n, "discipline", QStringLiteral("System"));
        tc.subsystem = readStr(n, "subsystem");
        tc.preconditions = readStr(n, "preconditions");
        tc.testEquipment = readStrList(n, "test_equipment");
        tc.environmentalConditions = readStr(n, "environmental_conditions");
        tc.estimatedDurationMin = readInt(n, "estimated_duration_min", 15);
        tc.postconditions = readStr(n, "postconditions");
        if (n["steps"] && n["steps"].IsSequence()) {
            int idx = 1;
            for (const auto& st : n["steps"]) {
                TestStep s;
                s.stepNumber = readInt(st, "step_number", idx++);
                s.action = readStr(st, "action");
                s.testData = readStr(st, "test_data");
                s.expectedResult = readStr(st, "expected_result");
                tc.steps.append(s);
            }
        }
        tc.owner = readStr(n, "owner");
        tc.createdAt = readStr(n, "created_at");
        tc.updatedAt = readStr(n, "updated_at");
        tc.tags = readStrList(n, "tags");
        tc.typeFields = readStrMap(n, "type_fields");
        tc.links = readLinks(n);
        tc.attachments = readAttachments(n);
        return tc;
    } catch (const YAML::Exception& ex) {
        setError(errorOut, QString::fromUtf8(ex.what()));
        return std::nullopt;
    } catch (const std::exception& ex) {
        setError(errorOut, QString::fromUtf8(ex.what()));
        return std::nullopt;
    } catch (...) {
        setError(errorOut, QStringLiteral("Unknown YAML parse error"));
        return std::nullopt;
    }
}

QString YamlSerializer::toYaml(const TestPlan& p) {
    YAML::Emitter out;
    out.SetIndent(2);
    out << YAML::BeginMap;
    emitStr(out, "id", p.id);
    emitStr(out, "title", p.title);
    emitStr(out, "milestone_id", p.milestoneId);
    emitStr(out, "scope", p.scope);
    emitStr(out, "entry_criteria", p.entryCriteria);
    emitStr(out, "exit_criteria", p.exitCriteria);
    emitStrList(out, "build_ids", p.buildIds);
    emitStrList(out, "test_case_ids", p.testCaseIds);
    emitStr(out, "owner", p.owner);
    emitStr(out, "version", p.version);
    emitStr(out, "created_at", p.createdAt);
    emitStr(out, "updated_at", p.updatedAt);
    emitLinks(out, p.links);
    emitAttachments(out, p.attachments);
    out << YAML::EndMap;
    return finishEmitter(out);
}

std::optional<TestPlan> YamlSerializer::testPlanFromYaml(const QString& yaml, QString* errorOut) {
    const auto rootOpt = loadYamlMap(yaml, errorOut);
    if (!rootOpt) return std::nullopt;
    try {
        const YAML::Node& n = *rootOpt;
        TestPlan p;
        p.id = readStr(n, "id");
        p.title = readStr(n, "title");
        p.milestoneId = readStr(n, "milestone_id");
        p.scope = readStr(n, "scope");
        p.entryCriteria = readStr(n, "entry_criteria");
        p.exitCriteria = readStr(n, "exit_criteria");
        p.buildIds = readStrList(n, "build_ids");
        p.testCaseIds = readStrList(n, "test_case_ids");
        p.owner = readStr(n, "owner");
        p.version = readStr(n, "version", QStringLiteral("1.0"));
        p.createdAt = readStr(n, "created_at");
        p.updatedAt = readStr(n, "updated_at");
        p.links = readLinks(n);
        p.attachments = readAttachments(n);
        return p;
    } catch (const YAML::Exception& ex) {
        setError(errorOut, QString::fromUtf8(ex.what()));
        return std::nullopt;
    } catch (const std::exception& ex) {
        setError(errorOut, QString::fromUtf8(ex.what()));
        return std::nullopt;
    } catch (...) {
        setError(errorOut, QStringLiteral("Unknown YAML parse error"));
        return std::nullopt;
    }
}

QString YamlSerializer::toYaml(const TestBuild& b) {
    YAML::Emitter out;
    out.SetIndent(2);
    out << YAML::BeginMap;
    emitStr(out, "id", b.id);
    emitStr(out, "name", b.name);
    emitStr(out, "hardware_rev", b.hardwareRev);
    emitStr(out, "firmware_rev", b.firmwareRev);
    emitStr(out, "release_date", b.releaseDate);
    emitStr(out, "status", b.status.isEmpty() ? QStringLiteral("Active") : b.status);
    emitStr(out, "notes", b.notes);
    emitStr(out, "created_at", b.createdAt);
    emitStr(out, "updated_at", b.updatedAt);
    emitStrList(out, "tags", b.tags);
    emitLinks(out, b.links);
    emitAttachments(out, b.attachments);
    out << YAML::EndMap;
    return finishEmitter(out);
}

std::optional<TestBuild> YamlSerializer::testBuildFromYaml(const QString& yaml, QString* errorOut) {
    const auto rootOpt = loadYamlMap(yaml, errorOut);
    if (!rootOpt) return std::nullopt;
    try {
        const YAML::Node& n = *rootOpt;
        TestBuild b;
        b.id = readStr(n, "id");
        b.name = readStr(n, "name");
        b.hardwareRev = readStr(n, "hardware_rev");
        b.firmwareRev = readStr(n, "firmware_rev");
        b.releaseDate = readStr(n, "release_date");
        b.status = readStr(n, "status", QStringLiteral("Active"));
        if (b.status.isEmpty()) b.status = QStringLiteral("Active");
        b.notes = readStr(n, "notes");
        b.createdAt = readStr(n, "created_at");
        b.updatedAt = readStr(n, "updated_at");
        b.tags = readStrList(n, "tags");
        b.links = readLinks(n);
        b.attachments = readAttachments(n);
        return b;
    } catch (const YAML::Exception& ex) {
        setError(errorOut, QString::fromUtf8(ex.what()));
        return std::nullopt;
    } catch (const std::exception& ex) {
        setError(errorOut, QString::fromUtf8(ex.what()));
        return std::nullopt;
    } catch (...) {
        setError(errorOut, QStringLiteral("Unknown YAML parse error"));
        return std::nullopt;
    }
}

QString YamlSerializer::toYaml(const TestExecution& ex) {
    YAML::Emitter out;
    out.SetIndent(2);
    out << YAML::BeginMap;
    emitStr(out, "id", ex.id);
    emitStr(out, "test_plan_id", ex.testPlanId);
    emitStr(out, "test_case_id", ex.testCaseId);
    emitStr(out, "test_case_version", ex.testCaseVersion);
    emitStr(out, "build_id", ex.buildId);
    emitStr(out, "executed_by", ex.executedBy);
    emitStr(out, "executed_at", ex.executedAt);
    out << YAML::Key << "actual_duration_min" << YAML::Value << ex.actualDurationMin;
    emitStr(out, "uut_id", ex.uutId);
    emitStr(out, "environment_used", ex.environmentUsed);
    emitStr(out, "overall_status", ex.overallStatus);
    out << YAML::Key << "step_results" << YAML::Value << YAML::BeginSeq;
    for (const auto& sr : ex.stepResults) {
        out << YAML::BeginMap;
        out << YAML::Key << "step_number" << YAML::Value << sr.stepNumber;
        emitStr(out, "status", sr.status);
        emitStr(out, "actual_result", sr.actualResult);
        emitStr(out, "measured_value", sr.measuredValue);
        emitStr(out, "notes", sr.notes);
        if (!sr.attachments.isEmpty()) {
            emitAttachments(out, sr.attachments);
        }
        out << YAML::EndMap;
    }
    out << YAML::EndSeq;
    emitStr(out, "summary_notes", ex.summaryNotes);
    emitStr(out, "version", ex.version);
    emitLinks(out, ex.links);
    emitAttachments(out, ex.attachments);
    out << YAML::EndMap;
    return finishEmitter(out);
}

std::optional<TestExecution> YamlSerializer::testExecutionFromYaml(const QString& yaml, QString* errorOut) {
    const auto rootOpt = loadYamlMap(yaml, errorOut);
    if (!rootOpt) return std::nullopt;
    try {
        const YAML::Node& n = *rootOpt;
        TestExecution ex;
        ex.id = readStr(n, "id");
        ex.testPlanId = readStr(n, "test_plan_id");
        ex.testCaseId = readStr(n, "test_case_id");
        ex.testCaseVersion = readStr(n, "test_case_version");
        ex.buildId = readStr(n, "build_id");
        ex.executedBy = readStr(n, "executed_by");
        ex.executedAt = readStr(n, "executed_at");
        ex.actualDurationMin = readInt(n, "actual_duration_min", 0);
        ex.uutId = readStr(n, "uut_id");
        ex.environmentUsed = readStr(n, "environment_used");
        ex.overallStatus = readStr(n, "overall_status", QStringLiteral("NotRun"));
        if (n["step_results"] && n["step_results"].IsSequence()) {
            int idx = 1;
            for (const auto& sr : n["step_results"]) {
                TestStepResult r;
                r.stepNumber = readInt(sr, "step_number", idx++);
                r.status = readStr(sr, "status", QStringLiteral("NotRun"));
                r.actualResult = readStr(sr, "actual_result");
                r.measuredValue = readStr(sr, "measured_value");
                r.notes = readStr(sr, "notes");
                r.attachments = readAttachments(sr);
                ex.stepResults.append(r);
            }
        }
        ex.summaryNotes = readStr(n, "summary_notes");
        ex.version = readStr(n, "version", QStringLiteral("1.0"));
        ex.links = readLinks(n);
        ex.attachments = readAttachments(n);
        return ex;
    } catch (const YAML::Exception& ex) {
        setError(errorOut, QString::fromUtf8(ex.what()));
        return std::nullopt;
    } catch (const std::exception& ex) {
        setError(errorOut, QString::fromUtf8(ex.what()));
        return std::nullopt;
    } catch (...) {
        setError(errorOut, QStringLiteral("Unknown YAML parse error"));
        return std::nullopt;
    }
}

// ---------------------------------------------------------------------------
// FMEA
// ---------------------------------------------------------------------------
QString YamlSerializer::toYaml(const FmeaAnalysis& a) {
    YAML::Emitter out;
    out.SetIndent(2);
    out << YAML::BeginMap;
    emitStr(out, "id", a.id);
    emitStr(out, "title", a.title);
    emitStr(out, "fmea_type", a.fmeaType);
    emitStr(out, "standard", a.standard);
    emitStr(out, "discipline", a.discipline);
    emitStr(out, "subsystem", a.subsystem);
    emitStr(out, "platform_or_year", a.platformOrYear);
    emitStr(out, "revision", a.revision);
    emitStr(out, "status", a.status);
    emitStrList(out, "team_members", a.teamMembers);
    emitStr(out, "scope_boundaries", a.scopeBoundaries);
    emitStr(out, "created_at", a.createdAt);
    emitStr(out, "updated_at", a.updatedAt);
    emitLinks(out, a.links);
    emitAttachments(out, a.attachments);
    out << YAML::EndMap;
    return finishEmitter(out);
}

std::optional<FmeaAnalysis> YamlSerializer::fmeaAnalysisFromYaml(const QString& yaml, QString* errorOut) {
    const auto rootOpt = loadYamlMap(yaml, errorOut);
    if (!rootOpt) return std::nullopt;
    try {
        const YAML::Node& n = *rootOpt;
        FmeaAnalysis a;
        a.id = readStr(n, "id");
        a.title = readStr(n, "title");
        a.fmeaType = readStr(n, "fmea_type", QStringLiteral("DFMEA"));
        a.standard = readStr(n, "standard", QStringLiteral("AIAG-VDA-2019"));
        a.discipline = readStr(n, "discipline", QStringLiteral("System"));
        a.subsystem = readStr(n, "subsystem");
        a.platformOrYear = readStr(n, "platform_or_year");
        a.revision = readStr(n, "revision", QStringLiteral("1.0"));
        a.status = readStr(n, "status", QStringLiteral("Draft"));
        a.teamMembers = readStrList(n, "team_members");
        a.scopeBoundaries = readStr(n, "scope_boundaries");
        a.createdAt = readStr(n, "created_at");
        a.updatedAt = readStr(n, "updated_at");
        a.links = readLinks(n);
        a.attachments = readAttachments(n);
        return a;
    } catch (const YAML::Exception& ex) {
        setError(errorOut, QString::fromUtf8(ex.what()));
        return std::nullopt;
    } catch (const std::exception& ex) {
        setError(errorOut, QString::fromUtf8(ex.what()));
        return std::nullopt;
    } catch (...) {
        setError(errorOut, QStringLiteral("Unknown YAML parse error"));
        return std::nullopt;
    }
}

QString YamlSerializer::toYaml(const FmeaItem& f) {
    YAML::Emitter out;
    out.SetIndent(2);
    out << YAML::BeginMap;
    emitStr(out, "id", f.id);
    emitStr(out, "analysis_id", f.analysisId);
    emitStr(out, "fmea_type", f.fmeaType.isEmpty() ? QStringLiteral("DFMEA") : f.fmeaType);
    emitStr(out, "version", f.version);
    emitStr(out, "item_component", f.itemComponent);
    emitStr(out, "function_desc", f.functionDesc);
    emitStr(out, "requirement_ref", f.requirementRef);

    emitStr(out, "failure_mode", f.failureMode);
    emitStr(out, "effect_local", f.effectLocal);
    emitStr(out, "effect_system", f.effectSystem);
    emitStr(out, "effect_end_user", f.effectEndUser);
    out << YAML::Key << "severity" << YAML::Value << f.severity;
    emitStr(out, "classification", f.classification);
    emitStr(out, "failure_cause", f.failureCause);
    emitStr(out, "failure_mechanism", f.failureMechanism);

    emitStr(out, "prevention_controls", f.preventionControls);
    out << YAML::Key << "occurrence" << YAML::Value << f.occurrence;
    emitStr(out, "detection_controls", f.detectionControls);
    out << YAML::Key << "detection" << YAML::Value << f.detection;
    out << YAML::Key << "rpn" << YAML::Value << f.rpn();
    emitStr(out, "action_priority", f.actionPriority());

    emitStr(out, "risk_status", f.riskStatus);
    emitStr(out, "residual_risk_notes", f.residualRiskNotes);
    out << YAML::Key << "post_severity" << YAML::Value << f.postSeverity;
    out << YAML::Key << "post_occurrence" << YAML::Value << f.postOccurrence;
    out << YAML::Key << "post_detection" << YAML::Value << f.postDetection;
    out << YAML::Key << "post_rpn" << YAML::Value << f.postRpn();
    emitStr(out, "post_action_priority", f.postActionPriority());

    emitStr(out, "created_at", f.createdAt);
    emitStr(out, "updated_at", f.updatedAt);
    if (!f.tags.isEmpty()) emitStrList(out, "tags", f.tags);
    if (!f.typeFields.isEmpty()) emitStrMap(out, "type_fields", f.typeFields);
    emitComments(out, f.comments);
    emitLinks(out, f.links);
    emitAttachments(out, f.attachments);
    out << YAML::EndMap;
    return finishEmitter(out);
}

std::optional<FmeaItem> YamlSerializer::fmeaItemFromYaml(const QString& yaml, QString* errorOut) {
    const auto rootOpt = loadYamlMap(yaml, errorOut);
    if (!rootOpt) return std::nullopt;
    try {
        const YAML::Node& n = *rootOpt;
        FmeaItem f;
        f.id = readStr(n, "id");
        f.analysisId = readStr(n, "analysis_id");
        f.fmeaType = readStr(n, "fmea_type", QStringLiteral("DFMEA"));
        if (f.fmeaType.isEmpty()) f.fmeaType = QStringLiteral("DFMEA");
        f.version = readStr(n, "version", QStringLiteral("1.0"));
        f.itemComponent = readStr(n, "item_component");
        f.functionDesc = readStr(n, "function_desc");
        f.requirementRef = readStr(n, "requirement_ref");

        f.failureMode = readStr(n, "failure_mode");
        f.effectLocal = readStr(n, "effect_local");
        f.effectSystem = readStr(n, "effect_system");
        f.effectEndUser = readStr(n, "effect_end_user");
        f.severity = readInt(n, "severity", 5);
        f.classification = readStr(n, "classification", QStringLiteral("None"));
        f.failureCause = readStr(n, "failure_cause");
        f.failureMechanism = readStr(n, "failure_mechanism");

        f.preventionControls = readStr(n, "prevention_controls");
        f.occurrence = readInt(n, "occurrence", 3);
        f.detectionControls = readStr(n, "detection_controls");
        f.detection = readInt(n, "detection", 5);

        f.riskStatus = readStr(n, "risk_status", QStringLiteral("Open"));
        f.residualRiskNotes = readStr(n, "residual_risk_notes");
        f.postSeverity = readInt(n, "post_severity", 0);
        f.postOccurrence = readInt(n, "post_occurrence", 0);
        f.postDetection = readInt(n, "post_detection", 0);

        f.createdAt = readStr(n, "created_at");
        f.updatedAt = readStr(n, "updated_at");
        f.tags = readStrList(n, "tags");
        f.typeFields = readStrMap(n, "type_fields");
        f.comments = readComments(n);
        f.links = readLinks(n);
        f.attachments = readAttachments(n);
        return f;
    } catch (const YAML::Exception& ex) {
        setError(errorOut, QString::fromUtf8(ex.what()));
        return std::nullopt;
    } catch (const std::exception& ex) {
        setError(errorOut, QString::fromUtf8(ex.what()));
        return std::nullopt;
    } catch (...) {
        setError(errorOut, QStringLiteral("Unknown YAML parse error"));
        return std::nullopt;
    }
}

QString YamlSerializer::toYaml(const FmeaMitigation& m) {
    YAML::Emitter out;
    out.SetIndent(2);
    out << YAML::BeginMap;
    emitStr(out, "id", m.id);
    emitStr(out, "version", m.version);
    emitStr(out, "title", m.title);
    emitStr(out, "mitigation_type", m.mitigationType);
    emitStr(out, "control_strategy", m.controlStrategy);
    emitStr(out, "recommended_action", m.recommendedAction);
    emitStr(out, "owner", m.owner);
    emitStr(out, "target_date", m.targetDate);
    emitStr(out, "status", m.status);
    emitStr(out, "actions_taken", m.actionsTaken);
    emitStr(out, "completion_date", m.completionDate);
    emitStr(out, "verification_notes", m.verificationNotes);
    emitStr(out, "created_at", m.createdAt);
    emitStr(out, "updated_at", m.updatedAt);
    if (!m.tags.isEmpty()) emitStrList(out, "tags", m.tags);
    emitComments(out, m.comments);
    emitLinks(out, m.links);
    emitAttachments(out, m.attachments);
    out << YAML::EndMap;
    return finishEmitter(out);
}

std::optional<FmeaMitigation> YamlSerializer::fmeaMitigationFromYaml(const QString& yaml, QString* errorOut) {
    const auto rootOpt = loadYamlMap(yaml, errorOut);
    if (!rootOpt) return std::nullopt;
    try {
        const YAML::Node& n = *rootOpt;
        FmeaMitigation m;
        m.id = readStr(n, "id");
        m.version = readStr(n, "version", QStringLiteral("1.0"));
        m.title = readStr(n, "title");
        m.mitigationType = readStr(n, "mitigation_type", QStringLiteral("Prevention"));
        m.controlStrategy = readStr(n, "control_strategy", QStringLiteral("InherentlySafeDesign"));
        m.recommendedAction = readStr(n, "recommended_action");
        m.owner = readStr(n, "owner");
        m.targetDate = readStr(n, "target_date");
        m.status = readStr(n, "status", QStringLiteral("Open"));
        m.actionsTaken = readStr(n, "actions_taken");
        m.completionDate = readStr(n, "completion_date");
        m.verificationNotes = readStr(n, "verification_notes");
        m.createdAt = readStr(n, "created_at");
        m.updatedAt = readStr(n, "updated_at");
        m.tags = readStrList(n, "tags");
        m.comments = readComments(n);
        m.links = readLinks(n);
        m.attachments = readAttachments(n);
        return m;
    } catch (const YAML::Exception& ex) {
        setError(errorOut, QString::fromUtf8(ex.what()));
        return std::nullopt;
    } catch (const std::exception& ex) {
        setError(errorOut, QString::fromUtf8(ex.what()));
        return std::nullopt;
    } catch (...) {
        setError(errorOut, QStringLiteral("Unknown YAML parse error"));
        return std::nullopt;
    }
}

// ---------------------------------------------------------------------------
// Semantic SHA-256 Hashes (excludes links & timestamps to prevent loops)
// ---------------------------------------------------------------------------
QString YamlSerializer::semanticHashString(const QString& text) {
    return QString::fromLatin1(
        QCryptographicHash::hash(text.toUtf8(), QCryptographicHash::Sha256).toHex());
}

QString YamlSerializer::semanticHash(const WorkItem& item) {
    WorkItem copy = item;
    copy.links.clear();
    copy.updatedAt.clear();
    copy.createdAt.clear();
    return semanticHashString(toYaml(copy));
}

QString YamlSerializer::semanticHash(const RequirementSpec& spec) {
    RequirementSpec copy = spec;
    copy.updatedAt.clear();
    copy.createdAt.clear();
    return semanticHashString(toYaml(copy));
}

QString YamlSerializer::semanticHash(const Requirement& req) {
    Requirement copy = req;
    copy.links.clear();
    copy.updatedAt.clear();
    copy.createdAt.clear();
    return semanticHashString(toYaml(copy));
}

QString YamlSerializer::semanticHash(const TestSuite& suite) {
    TestSuite copy = suite;
    copy.updatedAt.clear();
    copy.createdAt.clear();
    return semanticHashString(toYaml(copy));
}

QString YamlSerializer::semanticHash(const TestCase& tc) {
    TestCase copy = tc;
    copy.links.clear();
    copy.updatedAt.clear();
    copy.createdAt.clear();
    return semanticHashString(toYaml(copy));
}

QString YamlSerializer::semanticHash(const TestPlan& plan) {
    TestPlan copy = plan;
    copy.links.clear();
    copy.updatedAt.clear();
    copy.createdAt.clear();
    return semanticHashString(toYaml(copy));
}

QString YamlSerializer::semanticHash(const TestBuild& build) {
    TestBuild copy = build;
    copy.links.clear();
    copy.updatedAt.clear();
    copy.createdAt.clear();
    return semanticHashString(toYaml(copy));
}

QString YamlSerializer::semanticHash(const TestExecution& exec) {
    TestExecution copy = exec;
    copy.links.clear();
    return semanticHashString(toYaml(copy));
}

QString YamlSerializer::semanticHash(const FmeaAnalysis& analysis) {
    FmeaAnalysis copy = analysis;
    copy.links.clear();
    copy.updatedAt.clear();
    copy.createdAt.clear();
    return semanticHashString(toYaml(copy));
}

QString YamlSerializer::semanticHash(const FmeaItem& item) {
    FmeaItem copy = item;
    copy.links.clear();
    copy.updatedAt.clear();
    copy.createdAt.clear();
    return semanticHashString(toYaml(copy));
}

QString YamlSerializer::semanticHash(const FmeaMitigation& mitigation) {
    FmeaMitigation copy = mitigation;
    copy.links.clear();
    copy.updatedAt.clear();
    copy.createdAt.clear();
    return semanticHashString(toYaml(copy));
}

QString YamlSerializer::semanticHash(const Sprint& sp) {
    Sprint copy = sp;
    copy.links.clear();
    copy.updatedAt.clear();
    copy.createdAt.clear();
    return semanticHashString(toYaml(copy));
}

// ---------------------------------------------------------------------------
// Artifact History Serialization
// ---------------------------------------------------------------------------
QString YamlSerializer::serializeHistory(const QList<ArtifactHistoryEntry>& entries) {
    YAML::Emitter out;
    out << YAML::BeginMap;
    out << YAML::Key << "revisions" << YAML::Value << YAML::BeginSeq;
    for (const auto& e : entries) {
        out << YAML::BeginMap;
        out << YAML::Key << "revision" << YAML::Value << e.revision;
        emitStr(out, "timestamp", e.timestamp);
        emitStr(out, "author", e.author);
        emitStr(out, "version", e.version);
        emitStr(out, "content_hash", e.contentHash);
        emitStr(out, "previous_hash", e.previousHash);
        emitStr(out, "change_summary", e.changeSummary);
        out << YAML::Key << "changes" << YAML::Value << YAML::BeginSeq;
        for (const auto& ch : e.changes) {
            out << YAML::BeginMap;
            emitStr(out, "field", ch.field);
            emitStr(out, "old_value", ch.oldValue);
            emitStr(out, "new_value", ch.newValue);
            out << YAML::EndMap;
        }
        out << YAML::EndSeq;
        out << YAML::EndMap;
    }
    out << YAML::EndSeq;
    out << YAML::EndMap;
    return fromStd(out.c_str()) + QLatin1Char('\n');
}

QList<ArtifactHistoryEntry> YamlSerializer::deserializeHistory(const QString& yamlText, QString* errorOut) {
    QList<ArtifactHistoryEntry> out;
    if (yamlText.trimmed().isEmpty()) return out;
    try {
        YAML::Node root = YAML::Load(toStd(yamlText));
        YAML::Node seq;
        if (root && root.IsMap() && root["revisions"] && root["revisions"].IsSequence()) {
            seq = root["revisions"];
        } else if (root && root.IsSequence()) {
            seq = root;
        } else {
            setError(errorOut, QStringLiteral("YAML history root is not a sequence or revisions mapping"));
            return out;
        }
        for (const auto& n : seq) {
            if (!n || !n.IsMap()) continue;
            ArtifactHistoryEntry e;
            e.revision = readInt(n, "revision", 1);
            e.timestamp = readStr(n, "timestamp");
            e.author = readStr(n, "author");
            e.version = readStr(n, "version");
            e.contentHash = readStr(n, "content_hash");
            e.previousHash = readStr(n, "previous_hash");
            e.changeSummary = readStr(n, "change_summary");
            if (n["changes"] && n["changes"].IsSequence()) {
                for (const auto& cn : n["changes"]) {
                    if (!cn || !cn.IsMap()) continue;
                    FieldChange ch;
                    ch.field = readStr(cn, "field");
                    ch.oldValue = readStr(cn, "old_value");
                    ch.newValue = readStr(cn, "new_value");
                    if (!ch.field.isEmpty()) e.changes.append(ch);
                }
            }
            out.append(e);
        }
    } catch (const YAML::Exception& ex) {
        setError(errorOut, QString::fromUtf8(ex.what()));
        return {};
    } catch (const std::exception& ex) {
        setError(errorOut, QString::fromUtf8(ex.what()));
        return {};
    } catch (...) {
        setError(errorOut, QStringLiteral("Unknown YAML parse error"));
        return {};
    }
    return out;
}

// ---------------------------------------------------------------------------
// Structured Field-Level Diffs
// ---------------------------------------------------------------------------
namespace {

void diffStr(QList<FieldChange>& out, const QString& field, const QString& a, const QString& b) {
    if (a != b) {
        out.append(FieldChange{field, a, b});
    }
}

void diffInt(QList<FieldChange>& out, const QString& field, int a, int b) {
    if (a != b) {
        out.append(FieldChange{field, QString::number(a), QString::number(b)});
    }
}

void diffDouble(QList<FieldChange>& out, const QString& field, double a, double b) {
    if (std::abs(a - b) > 1e-6) {
        out.append(FieldChange{field, QString::number(a, 'g', 6), QString::number(b, 'g', 6)});
    }
}

void diffStrList(QList<FieldChange>& out, const QString& field, const QStringList& a, const QStringList& b) {
    if (a != b) {
        out.append(FieldChange{field, a.join(QStringLiteral(", ")), b.join(QStringLiteral(", "))});
    }
}

QString formatWsjf(const WsjfScore& w) {
    return QStringLiteral("BV=%1, TC=%2, RR=%3, Size=%4 (WSJF=%5)")
        .arg(w.businessValue)
        .arg(w.timeCriticality)
        .arg(w.riskReduction)
        .arg(w.jobSize)
        .arg(w.value(), 0, 'f', 2);
}

QString formatAcceptanceCriteria(const QList<AcceptanceCriterion>& list) {
    QStringList lines;
    lines.reserve(list.size());
    for (const auto& ac : list) {
        lines.append(QStringLiteral("%1 %2").arg(ac.done ? QStringLiteral("[x]") : QStringLiteral("[ ]"), ac.text));
    }
    return lines.join(QLatin1Char('\n'));
}

QString formatCustomFields(const QMap<QString, QString>& map) {
    QStringList parts;
    for (auto it = map.cbegin(); it != map.cend(); ++it) {
        parts.append(QStringLiteral("%1=%2").arg(it.key(), it.value()));
    }
    return parts.join(QStringLiteral("; "));
}

QString formatComments(const QList<CommentEntry>& list) {
    QStringList lines;
    lines.reserve(list.size());
    for (const auto& c : list) {
        lines.append(QStringLiteral("[%1] %2: %3").arg(c.timestamp, c.author, c.body));
    }
    return lines.join(QLatin1Char('\n'));
}

QString formatAcceptanceThreshold(const AcceptanceThreshold& t) {
    QStringList parts;
    if (!t.target.isEmpty()) parts.append(t.target);
    if (!t.tolerance.isEmpty()) parts.append(QStringLiteral("±%1").arg(t.tolerance));
    if (!t.unit.isEmpty()) parts.append(t.unit);
    return parts.join(QLatin1Char(' '));
}

QString formatTestSteps(const QList<TestStep>& steps) {
    QStringList lines;
    lines.reserve(steps.size());
    for (const auto& s : steps) {
        QString line = QStringLiteral("%1. %2").arg(s.stepNumber).arg(s.action);
        if (!s.testData.isEmpty()) {
            line += QStringLiteral(" | Data: %1").arg(s.testData);
        }
        if (!s.expectedResult.isEmpty()) {
            line += QStringLiteral(" | Expected: %1").arg(s.expectedResult);
        }
        lines.append(line);
    }
    return lines.join(QLatin1Char('\n'));
}

} // namespace

QList<FieldChange> YamlSerializer::diffWorkItem(const WorkItem& before, const WorkItem& after) {
    QList<FieldChange> out;
    diffStr(out, QStringLiteral("Type"), before.workItemType, after.workItemType);
    diffStr(out, QStringLiteral("Title"), before.summary, after.summary);
    diffStr(out, QStringLiteral("Parent"), before.parentId, after.parentId);
    diffStr(out, QStringLiteral("Phase"), before.phaseId, after.phaseId);
    diffStr(out, QStringLiteral("Milestone"), before.milestoneId, after.milestoneId);
    diffStr(out, QStringLiteral("Version"), before.version, after.version);
    diffStr(out, QStringLiteral("Discipline"), before.discipline, after.discipline);
    diffStr(out, QStringLiteral("Subsystem"), before.subsystem, after.subsystem);
    diffStr(out, QStringLiteral("Filed Against"), before.filedAgainst, after.filedAgainst);
    diffStr(out, QStringLiteral("Found In"), before.foundIn, after.foundIn);
    diffStr(out, QStringLiteral("Status"), before.status, after.status);
    diffStr(out, QStringLiteral("Resolution"), before.resolution, after.resolution);
    diffStr(out, QStringLiteral("Priority"), before.priority, after.priority);
    diffStr(out, QStringLiteral("Severity"), before.severity, after.severity);
    diffStr(out, QStringLiteral("PI"), before.pi, after.pi);
    diffStr(out, QStringLiteral("Sprint"), before.sprint, after.sprint);
    diffStr(out, QStringLiteral("Target Release"), before.targetRelease, after.targetRelease);
    diffInt(out, QStringLiteral("Story Points"), before.storyPoints, after.storyPoints);
    if (before.wsjf.businessValue != after.wsjf.businessValue ||
        before.wsjf.timeCriticality != after.wsjf.timeCriticality ||
        before.wsjf.riskReduction != after.wsjf.riskReduction ||
        before.wsjf.jobSize != after.wsjf.jobSize) {
        out.append(FieldChange{QStringLiteral("WSJF"), formatWsjf(before.wsjf), formatWsjf(after.wsjf)});
    }
    diffStr(out, QStringLiteral("Owner"), before.owner, after.owner);
    diffStr(out, QStringLiteral("Creator"), before.creator, after.creator);
    diffStrList(out, QStringLiteral("Reviewers"), before.reviewers, after.reviewers);
    diffDouble(out, QStringLiteral("Estimated Hours"), before.estimatedHours, after.estimatedHours);
    diffDouble(out, QStringLiteral("Spent Hours"), before.spentHours, after.spentHours);
    diffDouble(out, QStringLiteral("Remaining Hours"), before.remainingHours, after.remainingHours);
    diffInt(out, QStringLiteral("Percent Complete"), before.percentComplete, after.percentComplete);
    diffStr(out, QStringLiteral("Start Date"), before.startDate, after.startDate);
    diffStr(out, QStringLiteral("Due Date"), before.dueDate, after.dueDate);
    diffStr(out, QStringLiteral("Description"), before.description, after.description);
    diffStr(out, QStringLiteral("Acceptance Criteria"),
            formatAcceptanceCriteria(before.acceptanceCriteria),
            formatAcceptanceCriteria(after.acceptanceCriteria));
    diffStr(out, QStringLiteral("Technical Notes"), before.technicalNotes, after.technicalNotes);
    diffStr(out, QStringLiteral("Steps to Reproduce"), before.stepsToReproduce, after.stepsToReproduce);
    diffStr(out, QStringLiteral("Environment"), before.environment, after.environment);
    diffStr(out, QStringLiteral("Root Cause"), before.rootCause, after.rootCause);
    diffStr(out, QStringLiteral("Corrective Action"), before.correctiveAction, after.correctiveAction);
    diffStr(out, QStringLiteral("Sponsor"), before.sponsor, after.sponsor);
    diffStr(out, QStringLiteral("Business Case"), before.businessCase, after.businessCase);
    diffStr(out, QStringLiteral("Scope Boundaries"), before.scopeBoundaries, after.scopeBoundaries);
    diffStr(out, QStringLiteral("Budget Estimate"), before.budgetEstimate, after.budgetEstimate);
    diffStr(out, QStringLiteral("Benefit Hypothesis"), before.benefitHypothesis, after.benefitHypothesis);
    diffStr(out, QStringLiteral("Target Stakeholders"), before.targetStakeholders, after.targetStakeholders);
    diffStr(out, QStringLiteral("User Role (As a)"), before.userRole, after.userRole);
    diffStr(out, QStringLiteral("User Benefit (So that)"), before.userBenefit, after.userBenefit);
    diffStr(out, QStringLiteral("Activity Type"), before.activityType, after.activityType);
    diffStr(out, QStringLiteral("Deliverable"), before.deliverable, after.deliverable);
    diffStr(out, QStringLiteral("Detection Phase"), before.detectionPhase, after.detectionPhase);
    diffStr(out, QStringLiteral("Reproducibility"), before.reproducibility, after.reproducibility);
    diffStr(out, QStringLiteral("Workaround / Containment"), before.workaround, after.workaround);
    diffStr(out, QStringLiteral("Change Stage"), before.changeOrderKind, after.changeOrderKind);
    diffStr(out, QStringLiteral("Change Class"), before.changeClass, after.changeClass);
    diffStr(out, QStringLiteral("Change Urgency"), before.changeUrgency, after.changeUrgency);
    diffStr(out, QStringLiteral("Affected Baseline"), before.affectedBaseline, after.affectedBaseline);
    diffStr(out, QStringLiteral("Affected Items"), before.affectedItems, after.affectedItems);
    diffStr(out, QStringLiteral("Proposed Solution"), before.proposedSolution, after.proposedSolution);
    diffStr(out, QStringLiteral("Technical & Safety Impact"), before.technicalImpact, after.technicalImpact);
    diffStr(out, QStringLiteral("Cost Impact"), before.costImpact, after.costImpact);
    diffStr(out, QStringLiteral("Schedule Impact"), before.scheduleImpact, after.scheduleImpact);
    diffStr(out, QStringLiteral("CCB Disposition"), before.ccbDecision, after.ccbDecision);
    diffStr(out, QStringLiteral("CCB Decision Date"), before.ccbDecisionDate, after.ccbDecisionDate);
    diffStr(out, QStringLiteral("CCB Notes"), before.ccbNotes, after.ccbNotes);
    diffStrList(out, QStringLiteral("Tags"), before.tags, after.tags);
    if (before.customFields != after.customFields) {
        out.append(FieldChange{QStringLiteral("Custom Fields"),
                               formatCustomFields(before.customFields),
                               formatCustomFields(after.customFields)});
    }
    diffStr(out, QStringLiteral("Comments"), formatComments(before.comments), formatComments(after.comments));
    return out;
}

QList<FieldChange> YamlSerializer::diffRequirement(const Requirement& before, const Requirement& after) {
    QList<FieldChange> out;
    diffStr(out, QStringLiteral("Specification"), before.specId, after.specId);
    diffStr(out, QStringLiteral("Spec Level"), before.specLevel, after.specLevel);
    diffStr(out, QStringLiteral("Parent Requirement"), before.parentReqId, after.parentReqId);
    diffStr(out, QStringLiteral("Item Kind"), before.itemKind, after.itemKind);
    diffStr(out, QStringLiteral("Title"), before.title, after.title);
    diffStr(out, QStringLiteral("Version"), before.version, after.version);
    diffStr(out, QStringLiteral("Baseline"), before.baseline, after.baseline);
    diffStr(out, QStringLiteral("Status"), before.status, after.status);
    diffStr(out, QStringLiteral("Type"), before.reqType, after.reqType);
    diffStr(out, QStringLiteral("Discipline"), before.discipline, after.discipline);
    diffStr(out, QStringLiteral("Subsystem"), before.subsystem, after.subsystem);
    diffStr(out, QStringLiteral("Priority"), before.priority, after.priority);
    diffStr(out, QStringLiteral("Risk Level"), before.riskLevel, after.riskLevel);
    diffStr(out, QStringLiteral("Safety Level"), before.safetyLevel, after.safetyLevel);
    diffStr(out, QStringLiteral("Statement"), before.statement, after.statement);
    diffStr(out, QStringLiteral("Rationale"), before.rationale, after.rationale);
    diffStr(out, QStringLiteral("Assumptions"), before.assumptions, after.assumptions);
    diffStr(out, QStringLiteral("Source Reference"), before.sourceReference, after.sourceReference);
    if (before.acceptanceThreshold.target != after.acceptanceThreshold.target ||
        before.acceptanceThreshold.tolerance != after.acceptanceThreshold.tolerance ||
        before.acceptanceThreshold.unit != after.acceptanceThreshold.unit) {
        out.append(FieldChange{QStringLiteral("Acceptance Threshold"),
                               formatAcceptanceThreshold(before.acceptanceThreshold),
                               formatAcceptanceThreshold(after.acceptanceThreshold)});
    }
    diffStrList(out, QStringLiteral("Verification Methods"), before.verificationMethods, after.verificationMethods);
    diffStr(out, QStringLiteral("Owner"), before.owner, after.owner);
    diffStr(out, QStringLiteral("Approver"), before.approver, after.approver);
    diffStr(out, QStringLiteral("Approved At"), before.approvedAt, after.approvedAt);
    diffStrList(out, QStringLiteral("Tags"), before.tags, after.tags);
    {
        QSet<QString> keys;
        for (auto it = before.typeFields.cbegin(); it != before.typeFields.cend(); ++it) keys.insert(it.key());
        for (auto it = after.typeFields.cbegin(); it != after.typeFields.cend(); ++it) keys.insert(it.key());
        QStringList sorted = keys.values();
        sorted.sort();
        for (const QString& k : sorted) {
            diffStr(out, requirementTypeFieldLabel(after.reqType, k),
                    before.typeFields.value(k), after.typeFields.value(k));
        }
    }
    diffStr(out, QStringLiteral("Comments"), formatComments(before.comments), formatComments(after.comments));
    return out;
}

QList<FieldChange> YamlSerializer::diffTestCase(const TestCase& before, const TestCase& after) {
    QList<FieldChange> out;
    diffStr(out, QStringLiteral("Test Suite"), before.suiteId, after.suiteId);
    diffStr(out, QStringLiteral("Title"), before.title, after.title);
    diffStr(out, QStringLiteral("Version"), before.version, after.version);
    diffStr(out, QStringLiteral("Status"), before.status, after.status);
    diffStr(out, QStringLiteral("Importance"), before.importance, after.importance);
    diffStr(out, QStringLiteral("Test Level"), before.testLevel, after.testLevel);
    diffStr(out, QStringLiteral("Execution Type"), before.executionType, after.executionType);
    diffStr(out, QStringLiteral("Discipline"), before.discipline, after.discipline);
    diffStr(out, QStringLiteral("Subsystem"), before.subsystem, after.subsystem);
    diffStr(out, QStringLiteral("Preconditions"), before.preconditions, after.preconditions);
    diffStrList(out, QStringLiteral("Test Equipment"), before.testEquipment, after.testEquipment);
    diffStr(out, QStringLiteral("Environmental Conditions"), before.environmentalConditions, after.environmentalConditions);
    diffInt(out, QStringLiteral("Estimated Duration (min)"), before.estimatedDurationMin, after.estimatedDurationMin);
    diffStr(out, QStringLiteral("Postconditions"), before.postconditions, after.postconditions);
    diffStr(out, QStringLiteral("Steps"), formatTestSteps(before.steps), formatTestSteps(after.steps));
    diffStr(out, QStringLiteral("Owner"), before.owner, after.owner);
    diffStrList(out, QStringLiteral("Tags"), before.tags, after.tags);
    {
        QSet<QString> keys;
        for (auto it = before.typeFields.cbegin(); it != before.typeFields.cend(); ++it) keys.insert(it.key());
        for (auto it = after.typeFields.cbegin(); it != after.typeFields.cend(); ++it) keys.insert(it.key());
        QStringList sorted = keys.values();
        sorted.sort();
        for (const QString& k : sorted) {
            diffStr(out, testCaseTypeFieldLabel(after.executionType, k),
                    before.typeFields.value(k), after.typeFields.value(k));
        }
    }
    return out;
}

QList<FieldChange> YamlSerializer::diffTestBuild(const TestBuild& before, const TestBuild& after) {
    QList<FieldChange> out;
    diffStr(out, QStringLiteral("Name"), before.name, after.name);
    diffStr(out, QStringLiteral("Status"), before.status, after.status);
    diffStr(out, QStringLiteral("Hardware Rev"), before.hardwareRev, after.hardwareRev);
    diffStr(out, QStringLiteral("Firmware Rev"), before.firmwareRev, after.firmwareRev);
    diffStr(out, QStringLiteral("Release Date"), before.releaseDate, after.releaseDate);
    diffStr(out, QStringLiteral("Notes"), before.notes, after.notes);
    diffStrList(out, QStringLiteral("Tags"), before.tags, after.tags);
    return out;
}

QList<FieldChange> YamlSerializer::diffFmeaItem(const FmeaItem& before, const FmeaItem& after) {
    QList<FieldChange> out;
    diffStr(out, QStringLiteral("Analysis"), before.analysisId, after.analysisId);
    diffStr(out, QStringLiteral("FMEA Type"), before.fmeaType, after.fmeaType);
    diffStr(out, QStringLiteral("Version"), before.version, after.version);
    diffStr(out, QStringLiteral("Component"), before.itemComponent, after.itemComponent);
    diffStr(out, QStringLiteral("Function"), before.functionDesc, after.functionDesc);
    diffStr(out, QStringLiteral("Requirement Ref"), before.requirementRef, after.requirementRef);
    diffStr(out, QStringLiteral("Failure Mode"), before.failureMode, after.failureMode);
    diffStr(out, QStringLiteral("Local Effect"), before.effectLocal, after.effectLocal);
    diffStr(out, QStringLiteral("System Effect"), before.effectSystem, after.effectSystem);
    diffStr(out, QStringLiteral("End User Effect"), before.effectEndUser, after.effectEndUser);
    diffInt(out, QStringLiteral("Severity"), before.severity, after.severity);
    diffStr(out, QStringLiteral("Classification"), before.classification, after.classification);
    diffStr(out, QStringLiteral("Failure Cause"), before.failureCause, after.failureCause);
    diffStr(out, QStringLiteral("Failure Mechanism"), before.failureMechanism, after.failureMechanism);
    diffStr(out, QStringLiteral("Prevention Controls"), before.preventionControls, after.preventionControls);
    diffInt(out, QStringLiteral("Occurrence"), before.occurrence, after.occurrence);
    diffStr(out, QStringLiteral("Detection Controls"), before.detectionControls, after.detectionControls);
    diffInt(out, QStringLiteral("Detection"), before.detection, after.detection);
    diffInt(out, QStringLiteral("RPN"), before.rpn(), after.rpn());
    diffStr(out, QStringLiteral("Risk Status"), before.riskStatus, after.riskStatus);
    diffStr(out, QStringLiteral("Residual Risk Notes"), before.residualRiskNotes, after.residualRiskNotes);
    diffInt(out, QStringLiteral("Post Severity"), before.postSeverity, after.postSeverity);
    diffInt(out, QStringLiteral("Post Occurrence"), before.postOccurrence, after.postOccurrence);
    diffInt(out, QStringLiteral("Post Detection"), before.postDetection, after.postDetection);
    diffInt(out, QStringLiteral("Post RPN"), before.postRpn(), after.postRpn());
    diffStrList(out, QStringLiteral("Tags"), before.tags, after.tags);
    {
        QSet<QString> keys;
        for (auto it = before.typeFields.cbegin(); it != before.typeFields.cend(); ++it) keys.insert(it.key());
        for (auto it = after.typeFields.cbegin(); it != after.typeFields.cend(); ++it) keys.insert(it.key());
        QStringList sorted = keys.values();
        sorted.sort();
        for (const QString& k : sorted) {
            diffStr(out, fmeaTypeFieldLabel(k),
                    before.typeFields.value(k), after.typeFields.value(k));
        }
    }
    diffStr(out, QStringLiteral("Comments"), formatComments(before.comments), formatComments(after.comments));
    return out;
}

QList<FieldChange> YamlSerializer::diffFmeaMitigation(const FmeaMitigation& before, const FmeaMitigation& after) {
    QList<FieldChange> out;
    diffStr(out, QStringLiteral("Version"), before.version, after.version);
    diffStr(out, QStringLiteral("Title"), before.title, after.title);
    diffStr(out, QStringLiteral("Mitigation Type"), before.mitigationType, after.mitigationType);
    diffStr(out, QStringLiteral("Control Strategy"), before.controlStrategy, after.controlStrategy);
    diffStr(out, QStringLiteral("Recommended Action"), before.recommendedAction, after.recommendedAction);
    diffStr(out, QStringLiteral("Owner"), before.owner, after.owner);
    diffStr(out, QStringLiteral("Target Date"), before.targetDate, after.targetDate);
    diffStr(out, QStringLiteral("Status"), before.status, after.status);
    diffStr(out, QStringLiteral("Actions Taken"), before.actionsTaken, after.actionsTaken);
    diffStr(out, QStringLiteral("Completion Date"), before.completionDate, after.completionDate);
    diffStr(out, QStringLiteral("Verification Notes"), before.verificationNotes, after.verificationNotes);
    diffStrList(out, QStringLiteral("Tags"), before.tags, after.tags);
    diffStr(out, QStringLiteral("Comments"), formatComments(before.comments), formatComments(after.comments));
    return out;
}

QList<FieldChange> YamlSerializer::diffWikiPage(const WikiPage& before, const WikiPage& after) {
    QList<FieldChange> out;
    diffStr(out, QStringLiteral("Title"), before.title, after.title);
    diffStr(out, QStringLiteral("Content"), before.content, after.content);
    return out;
}

} // namespace plm
