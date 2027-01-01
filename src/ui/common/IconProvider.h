#pragma once

#include "core/model/CommonTypes.h"
#include "ui/common/AppSettings.h"

#include <QApplication>
#include <QIcon>
#include <QPainter>
#include <QPixmap>
#include <QPolygonF>
#include <QString>
#include <QStyle>
#include <initializer_list>

namespace plm {

class IconProvider {
public:
    static QIcon icon(const char* name) {
        return QIcon(QStringLiteral(":/icons/%1.png").arg(QLatin1String(name)));
    }

    // Uses the OS/desktop icon theme (e.g. Chicago95, Breeze, Adwaita, Papirus — matching Evolution)
    // when "System Icon Theme" is enabled, with automatic fallback to bundled Silk icons.
    static QIcon themed(std::initializer_list<const char*> themeNames, const char* fallbackSilk) {
        if (AppSettings::iconThemeMode() != QLatin1String("bundled")) {
            for (const char* name : themeNames) {
                const QString n = QLatin1String(name);
                if (QIcon::hasThemeIcon(n)) {
                    return QIcon::fromTheme(n);
                }
            }
        }
        return icon(fallbackSilk);
    }

    // Main Modules
    static QIcon projectHome()  { return themed({"go-home", "user-home", "folder-home"}, "report"); }
    static QIcon dashboard()    { return themed({"view-grid", "user-desktop", "applications-other"}, "application_view_tile"); }
    static QIcon requirements() { return themed({"x-office-document", "text-x-generic", "document-properties"}, "page_white_text"); }
    static QIcon tasks()        { return themed({"view-task", "accessories-text-editor", "view-list-tree", "applications-development"}, "bricks"); }
    static QIcon tests()        { return themed({"emblem-default", "dialog-ok-apply", "task-complete"}, "tick"); }
    static QIcon fmea()         { return themed({"dialog-warning", "emblem-important", "security-medium"}, "error"); }
    static QIcon traceability() { return themed({"network-workgroup", "insert-link", "emblem-symbolic-link"}, "link"); }
    static QIcon wiki()         { return themed({"help-contents", "accessories-dictionary", "x-office-address-book"}, "book_open"); }
    static QIcon lifecycle()    { return themed({"flag", "bookmark-new", "emblem-favorite"}, "flag_blue"); }
    static QIcon kanban()       { return themed({"view-grid", "view-list-icons", "applications-other"}, "application_view_tile"); }
    static QIcon milestones()   { return themed({"flag", "bookmark-new"}, "flag_green"); }
    static QIcon baselines()    { return themed({"security-high", "emblem-readonly"}, "shield"); }

    // Projects & Folders
    static QIcon project()      { return themed({"folder", "inode-directory"}, "folder"); }
    static QIcon subproject()   { return themed({"folder-open", "folder-documents", "folder"}, "folder_page"); }
    static QIcon newSubproject(){ return themed({"folder-new", "document-new"}, "folder_add"); }

    // Work Item Trackers (IBM EWM style)
    static QIcon workItemType(const QString& type) {
        if (type == QLatin1String("Epic") || type == QLatin1String("PortfolioEpic"))
            return icon("crown"); // Bundled: theme icons for Epic collided with Feature's star
        if (type == QLatin1String("Feature") || type == QLatin1String("Capability"))
            return themed({"starred", "non-starred"}, "star");
        if (type == QLatin1String("Story"))
            return themed({"accessories-text-editor", "x-office-document", "text-x-generic"}, "book");
        if (type == QLatin1String("Defect") || type == QLatin1String("Bug"))
            return themed({"dialog-error", "process-stop", "emblem-important"}, "bug");
        if (type == QLatin1String("ChangeRequest") || type == QLatin1String("ECR") || type == QLatin1String("ECO"))
            return themed({"view-refresh", "mail-forward", "go-next"}, "arrow_switch");
        return themed({"preferences-system", "system-run", "emblem-system"}, "cog"); // Task / Enabler
    }

    // Unified Suite icon (Requirements, Tests, FMEA)
    static QIcon artifactSuite() { return themed({"folder-open", "folder-documents", "folder"}, "folder_page"); }

    // Requirements
    static QIcon reqModule()    { return artifactSuite(); }
    static QIcon reqHeading()   { return themed({"format-text-bold", "bookmark-new", "folder"}, "text_heading_1"); }
    static QIcon reqItem()      { return themed({"text-x-generic", "x-office-document", "document-new"}, "page_white_text"); }

    // Tests (IBM ETM style)
    static QIcon testPlan()     { return themed({"x-office-spreadsheet", "x-office-document", "document-properties"}, "report"); }
    static QIcon testSuite()    { return artifactSuite(); }
    static QIcon testCase()     { return themed({"text-x-generic", "document-properties"}, "page_white_text"); }
    static QIcon testBuild()    { return themed({"package-x-generic", "application-x-archive"}, "package"); }
    static QIcon testRun()      { return themed({"media-playback-start", "system-run"}, "control_play_blue"); }

    static QIcon testResult(const QString& status) {
        if (status == QLatin1String("Pass"))
            return themed({"emblem-default", "dialog-ok-apply"}, "tick");
        if (status == QLatin1String("Fail"))
            return themed({"dialog-error", "process-stop", "edit-delete"}, "cross");
        if (status == QLatin1String("Blocked") || status == QLatin1String("ConditionalPass"))
            return themed({"dialog-warning", "emblem-important"}, "error");
        return themed({"text-x-generic", "document-new"}, "page_white");
    }

    // FMEA (consistent per artifact type, independent of Action Priority)
    static QIcon fmeaWorksheet(){ return artifactSuite(); }
    static QIcon fmeaComponent(){ return themed({"package-x-generic", "preferences-system"}, "box"); }
    static QIcon fmeaMitigation(){ return themed({"security-high", "dialog-ok-apply", "emblem-default"}, "shield"); }
    static QIcon fmeaFailure(const QString& /*actionPriority*/ = {}) {
        return themed({"dialog-warning", "emblem-important"}, "error");
    }

    // Generic alert severity icons (e.g., status bar notification indicator)
    static QIcon alertSeverity(const QString& level) {
        if (level == QLatin1String("High"))
            return themed({"dialog-error", "emblem-important", "security-low"}, "exclamation");
        if (level == QLatin1String("Medium"))
            return themed({"dialog-warning", "security-medium"}, "error");
        return themed({"security-high", "emblem-default"}, "shield");
    }

    // Artifact Type generic
    static QIcon artifactType(ArtifactType t, const QString& subType = {}) {
        switch (t) {
        case ArtifactType::WorkItem:        return workItemType(subType);
        case ArtifactType::Requirement:     return subType == QLatin1String("Heading") ? reqHeading() : reqItem();
        case ArtifactType::RequirementSpec: return reqModule();
        case ArtifactType::TestSuite:       return testSuite();
        case ArtifactType::TestCase:        return testCase();
        case ArtifactType::TestPlan:        return testPlan();
        case ArtifactType::TestBuild:       return testBuild();
        case ArtifactType::TestExecution:   return testRun();
        case ArtifactType::FmeaAnalysis:    return fmeaWorksheet();
        case ArtifactType::FmeaItem:        return fmeaFailure();
        case ArtifactType::FmeaMitigation:  return fmeaMitigation();
        case ArtifactType::Milestone:       return themed({"flag", "bookmark-new"}, "flag_green");
        case ArtifactType::Sprint:          return sprint();
        case ArtifactType::Baseline:        return themed({"security-high", "emblem-readonly"}, "shield");
        default:                            return themed({"text-x-generic", "document-new"}, "page_white");
        }
    }

    // Common UI actions
    static QIcon link()         { return themed({"insert-link", "emblem-symbolic-link", "mail-forward"}, "link"); }
    static QIcon suspectLink()  { return themed({"dialog-warning", "emblem-important"}, "link_error"); }
    static QIcon upstream() {
        if (AppSettings::iconThemeMode() != QLatin1String("bundled")) {
            for (const char* name : {"go-previous", "arrow-left", "back"}) {
                const QString n = QLatin1String(name);
                if (QIcon::hasThemeIcon(n)) return QIcon::fromTheme(n);
            }
        }
        return QApplication::style() ? QApplication::style()->standardIcon(QStyle::SP_ArrowBack) : QIcon();
    }
    static QIcon downstream() {
        if (AppSettings::iconThemeMode() != QLatin1String("bundled")) {
            for (const char* name : {"go-next", "arrow-right", "forward"}) {
                const QString n = QLatin1String(name);
                if (QIcon::hasThemeIcon(n)) return QIcon::fromTheme(n);
            }
        }
        return QApplication::style() ? QApplication::style()->standardIcon(QStyle::SP_ArrowForward) : QIcon();
    }
    static QIcon attachment()   { return themed({"mail-attachment", "attach"}, "attach"); }
    static QIcon search()       { return themed({"edit-find", "system-search"}, "magnifier"); }
    static QIcon filter() {
        if (AppSettings::iconThemeMode() != QLatin1String("bundled")) {
            for (const char* name : {"view-filter", "funnel", "edit-filter"}) {
                const QString n = QLatin1String(name);
                if (QIcon::hasThemeIcon(n)) {
                    return QIcon::fromTheme(n);
                }
            }
        }
        auto renderFunnel = [](int sz) -> QPixmap {
            QPixmap pm(sz, sz);
            pm.fill(Qt::transparent);
            QPainter p(&pm);
            p.setRenderHint(QPainter::Antialiasing, true);
            const qreal s = sz / 16.0;
            QPolygonF poly;
            poly << QPointF(2.0 * s, 2.5 * s)
                 << QPointF(14.0 * s, 2.5 * s)
                 << QPointF(9.5 * s, 7.8 * s)
                 << QPointF(9.5 * s, 13.5 * s)
                 << QPointF(6.5 * s, 11.8 * s)
                 << QPointF(6.5 * s, 7.8 * s);
            p.setPen(QPen(QColor(44, 62, 80), 1.3 * s, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(QColor(135, 165, 195, 190));
            p.drawPolygon(poly);
            return pm;
        };
        QIcon ic;
        ic.addPixmap(renderFunnel(16));
        ic.addPixmap(renderFunnel(24));
        return ic;
    }
    static QIcon reload()       { return themed({"view-refresh"}, "arrow_refresh"); }
    static QIcon save()         { return themed({"document-save", "media-floppy"}, "disk"); }
    static QIcon inspector()    { return themed({"document-properties", "view-list-details", "dialog-information"}, "application_side_list"); }
    static QIcon sprint()       { return themed({"view-refresh", "go-jump"}, "arrow_switch"); }
    static QIcon gantt()        { return themed({"x-office-presentation", "office-calendar", "view-list-details"}, "chart_bar"); }
    static QIcon calendar()     { return themed({"office-calendar", "x-office-calendar"}, "calendar"); }
    static QIcon wikiPage()     { return themed({"text-x-generic", "document-new"}, "page_white"); }
    static QIcon editPage()     { return themed({"document-edit", "accessories-text-editor", "gtk-edit"}, "page_edit"); }
    static QIcon add()          { return themed({"list-add", "document-new"}, "add"); }
    static QIcon del()          { return themed({"edit-delete", "user-trash", "process-stop"}, "delete"); }
    static QIcon properties()   { return themed({"document-properties", "preferences-system", "configure"}, "wrench"); }
    static QIcon clone()        { return themed({"edit-copy", "document-new"}, "page_white_stack"); }
    static QIcon rename()       { return themed({"edit-rename", "document-edit", "accessories-text-editor"}, "page_edit"); }
    static QIcon columns()      { return themed({"view-list-details", "view-column", "x-office-spreadsheet"}, "table"); }
    static QIcon exportDoc()    { return themed({"document-export", "document-save-as", "document-save"}, "disk"); }
};

} // namespace plm
