#pragma once

#include "ui/dashboard/DashboardContext.h"
#include "ui/docks/ProjectExplorerDock.h"

#include <QString>
#include <QVariantMap>
#include <QWidget>
#include <functional>

namespace plm {

class DashboardWidgetBase : public QWidget {
    Q_OBJECT

public:
    DashboardWidgetBase(const QString& instanceId,
                        const QString& typeId,
                        QWidget* parent = nullptr)
        : QWidget(parent)
        , m_instanceId(instanceId)
        , m_typeId(typeId) {}

    ~DashboardWidgetBase() override = default;

    QString instanceId() const { return m_instanceId; }
    QString typeId() const { return m_typeId; }
    QVariantMap config() const { return m_config; }

    virtual void applyConfig(const QVariantMap& cfg) { m_config = cfg; }
    virtual void setEditMode(bool editing) { m_editMode = editing; }
    bool isEditMode() const { return m_editMode; }
    virtual void refreshData(const DashboardDataSnapshot& snap) = 0;

    // Optional inline settings form (shown when clicking the gear icon in DashboardWidgetFrame).
    // Call `onApply(updatedConfig)` to persist & refresh.
    virtual QWidget* createSettingsEditor(const DashboardDataSnapshot& snap,
                                          std::function<void(const QVariantMap&)> onApply,
                                          QWidget* parent) {
        Q_UNUSED(snap);
        Q_UNUSED(onApply);
        Q_UNUSED(parent);
        return nullptr;
    }

    virtual int defaultMinHeight() const { return 200; }

signals:
    void artifactSelected(const QString& artifactId);
    void requestOpenArtifactEditor(const QString& artifactId);
    void requestOpenSuspectLinks();
    void requestJumpToSprints();
    void requestSwitchModule(ModuleKind kind);
    void requestSelectProject(const QString& projectRelPath);
    void requestLocateArtifact(const QString& artifactId);
    void requestOpenInTraceability(const QString& artifactId);
    void requestOpenWikiPage(const QString& relMdPath);
    void requestShowGitStatus();
    void configModified(const QVariantMap& newConfig);

protected:
    QString m_instanceId;
    QString m_typeId;
    QVariantMap m_config;
    bool m_editMode = false;
};

} // namespace plm
