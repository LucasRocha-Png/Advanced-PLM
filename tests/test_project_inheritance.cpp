#include <QtTest/QtTest>

#include "core/model/ProjectConfig.h"
#include "core/service/InheritanceService.h"

using namespace plm;

class TestProjectInheritance : public QObject {
    Q_OBJECT
private slots:
    void threeLevelInheritanceAndOverrides() {
        ProjectNode root;
        root.rawConfig = makeDefaultProjectConfig(QStringLiteral("FSAE 2026"), QStringLiteral("SYS"), QStringLiteral("fsae"));
        root.rawConfig.customDefaults.insert(QStringLiteral("voltage_max"), QStringLiteral("600V"));

        // Level 2: Electronics subproject inherits everything, overrides subsystems & severity 10 label
        ProjectNode elec;
        elec.rawConfig.id = QStringLiteral("electronics");
        elec.rawConfig.name = QStringLiteral("Eletrônica HV/LV");
        elec.rawConfig.prefix = QStringLiteral("EL");
        elec.rawConfig.inherits = true;
        elec.rawConfig.subsystems = {QStringLiteral("BMS"), QStringLiteral("IMD"), QStringLiteral("TSAL")};
        elec.rawConfig.fmeaSeverityScale.insert(10, QStringLiteral("Choque elétrico fatal / Arco HV"));

        // Level 3: BMS sub-subproject inherits from Electronics
        ProjectNode bms;
        bms.rawConfig.id = QStringLiteral("bms");
        bms.rawConfig.name = QStringLiteral("BMS Firmware");
        bms.rawConfig.prefix = QStringLiteral("BMS");
        bms.rawConfig.inherits = true;
        bms.rawConfig.customDefaults.insert(QStringLiteral("mcu"), QStringLiteral("STM32G4"));

        elec.subprojects.append(bms);
        root.subprojects.append(elec);

        InheritanceService::resolveTree(root);

        const auto& effElec = root.subprojects[0].effectiveConfig;
        QCOMPARE(effElec.disciplines, root.rawConfig.disciplines);
        QCOMPARE(effElec.subsystems, QStringList({QStringLiteral("BMS"), QStringLiteral("IMD"), QStringLiteral("TSAL")}));
        QCOMPARE(effElec.fmeaSeverityScale.value(10), QStringLiteral("Choque elétrico fatal / Arco HV"));
        QCOMPARE(effElec.fmeaSeverityScale.value(1), root.rawConfig.fmeaSeverityScale.value(1));

        const auto& effBms = root.subprojects[0].subprojects[0].effectiveConfig;
        QCOMPARE(effBms.subsystems, effElec.subsystems);
        QCOMPARE(effBms.customDefaults.value(QStringLiteral("voltage_max")), QStringLiteral("600V"));
        QCOMPARE(effBms.customDefaults.value(QStringLiteral("mcu")), QStringLiteral("STM32G4"));
    }
};

QTEST_MAIN(TestProjectInheritance)
#include "test_project_inheritance.moc"
