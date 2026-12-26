#include <QtTest/QtTest>

#include "core/model/CommonTypes.h"
#include "core/model/FmeaArtifacts.h"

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
