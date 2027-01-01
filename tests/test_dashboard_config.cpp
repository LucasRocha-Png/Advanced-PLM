#include <QtTest>

#include "core/model/DashboardConfig.h"
#include "core/model/DashboardLayoutTree.h"
#include "core/service/DashboardTemplates.h"
#include "core/service/WorkspaceService.h"
#include "core/storage/YamlSerializer.h"

#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

using namespace plm;

class TestDashboardConfig : public QObject {
    Q_OBJECT

private slots:
    void yamlRoundtripDefaultFourTabElmDashboard() {
        auto cfg = makeDefaultProjectConfig(QStringLiteral("Orion Rover"), QStringLiteral("ORN"), QStringLiteral("nasa_se"));
        DashboardConfig orig = DashboardTemplates::makeDefaultElmDashboard(&cfg);
        QCOMPARE(orig.tabs.size(), 4);
        QCOMPARE(orig.tabs[0].tabId, QStringLiteral("overview"));
        QCOMPARE(orig.tabs[0].columnLayout, TabColumnLayout::TwoLeftWide);
        QCOMPARE(orig.tabs[1].tabId, QStringLiteral("execution"));
        QCOMPARE(orig.tabs[2].tabId, QStringLiteral("quality"));
        QCOMPARE(orig.tabs[3].tabId, QStringLiteral("risk_trace"));

        const QString yaml = YamlSerializer::toYaml(orig);
        QVERIFY(yaml.contains(QStringLiteral("schema_version: 2")));
        QVERIFY(yaml.contains(QStringLiteral("inherit_from_parent: false")));
        QVERIFY(yaml.contains(QStringLiteral("layout: two_left_wide")));

        QString err;
        const auto parsed = YamlSerializer::dashboardConfigFromYaml(yaml, &err);
        QVERIFY2(parsed.has_value(), qPrintable(err));
        QCOMPARE(parsed->tabs.size(), orig.tabs.size());
        QCOMPARE(parsed->activeTabId, orig.activeTabId);
        QCOMPARE(parsed->tabs[0].widgets.size(), orig.tabs[0].widgets.size());
        QCOMPARE(parsed->tabs[0].columnLayout, TabColumnLayout::TwoLeftWide);

        // Verify multiline markdown & top banner column preserved
        const auto* mdWidget = parsed->tabs[0].findWidget(QStringLiteral("ov-notes"));
        QVERIFY(mdWidget != nullptr);
        QVERIFY(mdWidget->config.value(QStringLiteral("markdown")).toString().contains(QStringLiteral("Orion Rover")));
        const auto* banner = parsed->tabs[0].findWidget(QStringLiteral("ov-banner"));
        QVERIFY(banner != nullptr);
        QCOMPARE(banner->column, kDashboardTopZoneColumn);
    }

    void ibmElmColumnLayoutOperations() {
        DashboardTab tab = DashboardTemplates::makeBlankTab(QStringLiteral("Custom ELM"));
        QCOMPARE(tab.columnLayout, TabColumnLayout::TwoEqual);

        auto makeInst = [](const QString& id, const QString& type) {
            DashboardWidgetInstance w;
            w.instanceId = id;
            w.typeId = type;
            return w;
        };

        // Insert across top banner and 3 columns
        DashboardLayoutTree::setTabColumnLayout(tab, TabColumnLayout::ThreeEqual);
        DashboardLayoutTree::insertWidget(tab, makeInst(QStringLiteral("w-top"), QStringLiteral("project_banner")), kDashboardTopZoneColumn);
        DashboardLayoutTree::insertWidget(tab, makeInst(QStringLiteral("w-c0a"), QStringLiteral("markdown_text")), 0);
        DashboardLayoutTree::insertWidget(tab, makeInst(QStringLiteral("w-c0b"), QStringLiteral("work_items_query")), 0);
        DashboardLayoutTree::insertWidget(tab, makeInst(QStringLiteral("w-c2"),  QStringLiteral("fmea_high_risk")), 2);

        QCOMPARE(DashboardLayoutTree::widgetsInColumn(tab, kDashboardTopZoneColumn).size(), 1);
        QCOMPARE(DashboardLayoutTree::widgetsInColumn(tab, 0).size(), 2);
        QCOMPARE(DashboardLayoutTree::widgetsInColumn(tab, 2).size(), 1);

        // Move w-c0b before w-c0a in column 0
        QVERIFY(DashboardLayoutTree::moveWidget(tab, QStringLiteral("w-c0b"), 0, 0));
        const auto col0 = DashboardLayoutTree::widgetsInColumn(tab, 0);
        QCOMPARE(col0[0].instanceId, QStringLiteral("w-c0b"));
        QCOMPARE(col0[1].instanceId, QStringLiteral("w-c0a"));

        // Switch from 3 Columns -> 2 Columns -> w-c2 safely clamps into column 1 (zero widgets lost!)
        DashboardLayoutTree::setTabColumnLayout(tab, TabColumnLayout::TwoLeftWide);
        QCOMPARE(DashboardLayoutTree::widgetsInColumn(tab, 1).size(), 1);
        QCOMPARE(DashboardLayoutTree::widgetsInColumn(tab, 1)[0].instanceId, QStringLiteral("w-c2"));

        // Remove widget
        QVERIFY(DashboardLayoutTree::removeWidget(tab, QStringLiteral("w-c0a")));
        QCOMPARE(DashboardLayoutTree::widgetsInColumn(tab, 0).size(), 1);
    }

    void subprojectInheritanceAndAssetManagement() {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());

        WorkspaceService ws;
        auto rootCfg = makeDefaultProjectConfig(QStringLiteral("Vehicle Root"), QStringLiteral("VEH"), QStringLiteral("fsae"));
        QVERIFY(ws.createWorkspace(tmp.path(), rootCfg, true, QStringLiteral("fsae")));

        ProjectConfig subCfg;
        subCfg.name = QStringLiteral("Powertrain");
        subCfg.prefix = QStringLiteral("PT");
        subCfg.inherits = true;
        QVERIFY(ws.createSubproject(QString(), QStringLiteral("powertrain"), subCfg));
        const QString subPath = QStringLiteral("subprojects/powertrain");

        // Customize root Project Home
        DashboardConfig rootDash = ws.resolveDashboardConfig(QString());
        rootDash.tabs[0].title = QStringLiteral("Mission Control");
        QVERIFY(ws.saveDashboardConfig(QString(), rootDash));

        // Subproject inherits automatically from root
        bool inherited = false;
        QString source;
        DashboardConfig subDash = ws.resolveDashboardConfig(subPath, &inherited, &source);
        QVERIFY(inherited);
        QCOMPARE(source, QString());
        QCOMPARE(subDash.tabs[0].title, QStringLiteral("Mission Control"));

        // Break inheritance & customize locally
        QVERIFY(ws.setDashboardInheritFromParent(subPath, false));
        DashboardConfig subLocal = ws.resolveDashboardConfig(subPath, &inherited, &source);
        QVERIFY(!inherited);
        QCOMPARE(source, subPath);
        subLocal.tabs[0].title = QStringLiteral("Powertrain Bench");
        QVERIFY(ws.saveDashboardConfig(subPath, subLocal));

        // Verify local override persists
        DashboardConfig reloaded = ws.resolveDashboardConfig(subPath, &inherited, &source);
        QVERIFY(!inherited);
        QCOMPARE(reloaded.tabs[0].title, QStringLiteral("Powertrain Bench"));

        // Restore inheritance from parent
        QVERIFY(ws.setDashboardInheritFromParent(subPath, true));
        DashboardConfig reInherited = ws.resolveDashboardConfig(subPath, &inherited, &source);
        QVERIFY(inherited);
        QCOMPARE(reInherited.tabs[0].title, QStringLiteral("Mission Control"));

        // Image asset import + collision handling + path traversal guard
        const QString srcImg = tmp.path() + QStringLiteral("/cad render #1.png");
        {
            QFile f(srcImg);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("PNG_FAKE_BYTES");
        }
        const auto rel1 = ws.importDashboardImage(QString(), srcImg);
        const auto rel2 = ws.importDashboardImage(QString(), srcImg);
        QVERIFY(rel1.has_value());
        QVERIFY(rel2.has_value());
        QVERIFY(*rel1 != *rel2);
        QVERIFY(rel1->startsWith(QStringLiteral("home_assets/")));
        QVERIFY(!ws.removeDashboardImage(QString(), QStringLiteral("../project.yaml")));
        QVERIFY(ws.removeDashboardImage(QString(), *rel1));
        QVERIFY(!QFileInfo::exists(tmp.path() + QLatin1Char('/') + *rel1));
    }
};

QTEST_MAIN(TestDashboardConfig)
#include "test_dashboard_config.moc"
