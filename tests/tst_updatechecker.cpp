#include "TestClasses.h"
#include "UpdateChecker.h"

#include <QTest>

void TestUpdateChecker::versionCompare()
{
    QVERIFY(pixora::UpdateChecker::isNewer(QStringLiteral("1.0.1"), QStringLiteral("1.0.0")));
    QVERIFY(pixora::UpdateChecker::isNewer(QStringLiteral("1.1.0"), QStringLiteral("1.0.9")));
    QVERIFY(pixora::UpdateChecker::isNewer(QStringLiteral("2.0.0"), QStringLiteral("1.9.9")));
    QVERIFY(!pixora::UpdateChecker::isNewer(QStringLiteral("1.0.0"), QStringLiteral("1.0.0")));
    QVERIFY(!pixora::UpdateChecker::isNewer(QStringLiteral("1.0.0"), QStringLiteral("1.0.1")));
    QVERIFY(!pixora::UpdateChecker::isNewer(QString(), QStringLiteral("1.0.0")));
}

#include "tst_updatechecker.moc"
using namespace pixora;
