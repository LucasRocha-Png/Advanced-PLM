#include <QtTest/QtTest>

#include "core/model/ArtifactSchema.h"
#include "core/model/CommonTypes.h"
#include "core/model/FmeaArtifacts.h"
#include "core/service/AutoTagEngine.h"

using namespace plm;

class TestFmeaAndWsjf : public QObject {
    Q_OBJECT
private slots:
    void aiagVdaActionPriorityAndRpn() {
        QCOMPARE(FmeaCalculator::computeRpn(10, 5, 4), 200);
        QCOMPARE(FmeaCalculator::computeActionPriority(10, 6, 1), QStringLiteral("High"));
        QCOMPARE(FmeaCalculator::computeActionPriority(9, 4, 2), QStringLiteral("High"));
        QCOMPARE(FmeaCalculator::computeActionPriority(9, 4, 1), QStringLiteral("Medium"));
        QCOMPARE(FmeaCalculator::computeActionPriority(9, 1, 10), QStringLiteral("Low"));
        QCOMPARE(FmeaCalculator::computeActionPriority(5, 3, 4), QStringLiteral("Low"));
        QCOMPARE(FmeaCalculator::computeActionPriority(8, 7, 5), QStringLiteral("High"));
        QCOMPARE(FmeaCalculator::computeActionPriority(3, 9, 6), QStringLiteral("Medium"));
    }

    void canonicalHighRiskOpenRule() {
        FmeaItem item;
        item.severity = 9;
        item.occurrence = 5;
        item.detection = 4; // AP = High
        item.riskStatus = QStringLiteral("Open");
        QVERIFY(item.isHighRiskOpen());

        item.riskStatus = QStringLiteral("Mitigating");
        QVERIFY(item.isHighRiskOpen());

        item.riskStatus = QStringLiteral("Mitigated");
        QVERIFY(!item.isHighRiskOpen());

        item.riskStatus = QStringLiteral("Accepted");
        QVERIFY(!item.isHighRiskOpen());

        // Post-evaluation lowers AP to Medium while still Open -> no longer High-Risk Open
        item.riskStatus = QStringLiteral("Open");
        item.postSeverity = 9;
        item.postOccurrence = 4;
        item.postDetection = 1; // post AP = Medium
        QVERIFY(item.hasPostEvaluation());
        QCOMPARE(item.postActionPriority(), QStringLiteral("Medium"));
        QCOMPARE(item.effectiveActionPriority(), QStringLiteral("Medium"));
        QVERIFY(!item.isHighRiskOpen());

        // AutoTagEngine must agree with isHighRiskOpen()
        AutoTagConfig cfg;
        const QDate today(2026, 6, 15);
        const auto badgesReduced = AutoTagEngine::evaluateFmeaItem(item, cfg, true, false, today);
        for (const auto& b : badgesReduced) {
            QVERIFY(b.id != QLatin1String("high_risk"));
        }

        // Low pre-evaluation but High post-evaluation while Open/Mitigating -> High-Risk Open
        FmeaItem regressed;
        regressed.severity = 2;
        regressed.occurrence = 2;
        regressed.detection = 2; // pre AP = Low
        regressed.postSeverity = 10;
        regressed.postOccurrence = 6;
        regressed.postDetection = 3; // post AP = High
        regressed.riskStatus = QStringLiteral("Open");
        QVERIFY(regressed.isHighRiskOpen());

        regressed.riskStatus = QStringLiteral("Mitigating");
        QVERIFY(regressed.isHighRiskOpen());
        const auto badgesRegressed = AutoTagEngine::evaluateFmeaItem(regressed, cfg, true, false, today);
        bool foundHighRisk = false;
        for (const auto& b : badgesRegressed) {
            if (b.id == QLatin1String("high_risk")) foundHighRisk = true;
        }
        QVERIFY(foundHighRisk);

        // Same regressed post-AP but riskStatus Accepted -> not High-Risk Open
        regressed.riskStatus = QStringLiteral("Accepted");
        QVERIFY(!regressed.isHighRiskOpen());
        const auto badgesAccepted = AutoTagEngine::evaluateFmeaItem(regressed, cfg, true, false, today);
        for (const auto& b : badgesAccepted) {
            QVERIFY(b.id != QLatin1String("high_risk"));
        }
    }

    void fmeaMitigationStatusAndMetadataHelpers() {
        QCOMPARE(fmeaRiskStatuses(),
                 QStringList({QStringLiteral("Open"), QStringLiteral("Mitigating"),
                              QStringLiteral("Mitigated"), QStringLiteral("Accepted")}));
        QCOMPARE(fmeaMitigationStatuses(),
                 QStringList({QStringLiteral("Open"), QStringLiteral("InProgress"),
                              QStringLiteral("Completed"), QStringLiteral("Verified"),
                              QStringLiteral("Rejected")}));
        QCOMPARE(fmeaMitigationTypes(),
                 QStringList({QStringLiteral("Prevention"), QStringLiteral("Detection"),
                              QStringLiteral("SeverityReduction"), QStringLiteral("Containment")}));
        QCOMPARE(fmeaControlStrategies().size(), 5);

        FmeaMitigation m;
        QCOMPARE(m.status, QStringLiteral("Open"));
        QVERIFY(!m.isClosed());
        QVERIFY(!m.isVerified());

        m.status = QStringLiteral("InProgress");
        QVERIFY(!m.isClosed());
        QVERIFY(!m.isVerified());

        m.status = QStringLiteral("Completed");
        QVERIFY(m.isClosed());
        QVERIFY(!m.isVerified());

        m.status = QStringLiteral("Verified");
        QVERIFY(m.isClosed());
        QVERIFY(m.isVerified());

        m.status = QStringLiteral("Rejected");
        QVERIFY(m.isClosed());
        QVERIFY(!m.isVerified());

        // Case-insensitive status checks
        m.status = QStringLiteral("verified");
        QVERIFY(m.isClosed());
        QVERIFY(m.isVerified());
        m.status = QStringLiteral("rejected");
        QVERIFY(m.isClosed());
        QVERIFY(!m.isVerified());
    }

    void fmeaTypesDescriptionsAndSchemaProfiles() {
        const QStringList expectedTypes = {
            QStringLiteral("DFMEA"),
            QStringLiteral("PFMEA"),
            QStringLiteral("SFMEA"),
            QStringLiteral("UFMEA"),
            QStringLiteral("SWFMEA")
        };
        QCOMPARE(fmeaTypes(), expectedTypes);

        for (const QString& code : expectedTypes) {
            const QString display = fmeaTypeDisplayName(code);
            QVERIFY2(display.contains(code) && display.size() > code.size(),
                     qPrintable(QStringLiteral("Unexpected display name for %1: %2").arg(code, display)));
            const QString desc = fmeaTypeShortDescription(code);
            QVERIFY2(!desc.trimmed().isEmpty(), qPrintable(QStringLiteral("Empty short description for %1").arg(code)));

            const FmeaTypeProfile prof = fmeaTypeProfile(code);
            QCOMPARE(prof.fmeaType, code);
            QVERIFY(!prof.guidance.trimmed().isEmpty());
            QVERIFY(!prof.componentLabel.trimmed().isEmpty());
            QVERIFY(!prof.extraFields.isEmpty());
        }

        // Unknown type fallbacks
        QCOMPARE(fmeaTypeDisplayName(QStringLiteral("UNKNOWN")), QStringLiteral("UNKNOWN"));
        QVERIFY(fmeaTypeShortDescription(QStringLiteral("UNKNOWN")).isEmpty());
        QCOMPARE(fmeaTypeProfile(QStringLiteral("UNKNOWN")).fmeaType, QStringLiteral("DFMEA"));

        // UFMEA profile specifics (IEC 62366 / ISO 14971)
        const FmeaTypeProfile uProf = fmeaTypeProfile(QStringLiteral("UFMEA"));
        QVERIFY(uProf.guidance.contains(QStringLiteral("IEC 62366")));
        QVERIFY(uProf.componentLabel.contains(QStringLiteral("User Task")));
        QStringList uKeys;
        QStringList uCategories;
        for (const auto& f : uProf.extraFields) {
            uKeys.append(f.key);
            if (f.key == QLatin1String("use_error_category")) {
                QCOMPARE(f.kind, SchemaFieldKind::ComboBox);
                uCategories = f.options;
            }
        }
        QVERIFY(uKeys.contains(QStringLiteral("user_profile")));
        QVERIFY(uKeys.contains(QStringLiteral("use_error_category")));
        QVERIFY(uKeys.contains(QStringLiteral("use_environment")));
        QVERIFY(uKeys.contains(QStringLiteral("hmi_control_if")));
        QVERIFY(uCategories.contains(QStringLiteral("Perception")));
        QVERIFY(uCategories.contains(QStringLiteral("Cognition")));
        QVERIFY(uCategories.contains(QStringLiteral("Action")));
        QVERIFY(fmeaTypeFieldLabel(QStringLiteral("use_error_category")).contains(QStringLiteral("Use Error Category")));

        // SWFMEA profile specifics (IEC 61508 / ISO 26262)
        const FmeaTypeProfile swProf = fmeaTypeProfile(QStringLiteral("SWFMEA"));
        QVERIFY(swProf.guidance.contains(QStringLiteral("ISO 26262")));
        QVERIFY(swProf.componentLabel.contains(QStringLiteral("Software Module")));
        QStringList swKeys;
        QStringList swFaults;
        QStringList swIntegrity;
        for (const auto& f : swProf.extraFields) {
            swKeys.append(f.key);
            if (f.key == QLatin1String("sw_fault_type")) {
                QCOMPARE(f.kind, SchemaFieldKind::ComboBox);
                swFaults = f.options;
            } else if (f.key == QLatin1String("integrity_level")) {
                QCOMPARE(f.kind, SchemaFieldKind::ComboBox);
                swIntegrity = f.options;
            }
        }
        QVERIFY(swKeys.contains(QStringLiteral("sw_module")));
        QVERIFY(swKeys.contains(QStringLiteral("sw_fault_type")));
        QVERIFY(swKeys.contains(QStringLiteral("integrity_level")));
        QVERIFY(swFaults.contains(QStringLiteral("Concurrency / Race")));
        QVERIFY(swIntegrity.contains(QStringLiteral("ASIL-D")));
        QVERIFY(swIntegrity.contains(QStringLiteral("SIL-4")));
        QVERIFY(swIntegrity.contains(QStringLiteral("DAL-A")));
        QVERIFY(fmeaTypeFieldLabel(QStringLiteral("integrity_level")).contains(QStringLiteral("Safety Integrity Level")));
    }

    void wsjfCalculation() {
        WsjfScore s;
        s.businessValue = 8;
        s.timeCriticality = 5;
        s.riskReduction = 5;
        s.jobSize = 3;
        QCOMPARE(s.value(), 6.0);
    }
};

QTEST_MAIN(TestFmeaAndWsjf)
#include "test_fmea_and_wsjf.moc"
