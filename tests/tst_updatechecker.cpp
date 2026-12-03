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

void TestUpdateChecker::assetSelection()
{
    // 热更新优先 zip；跨平台资产不误选；macOS DMG 作为兜底
    const QStringList full = {
        QStringLiteral("Pixora-1.2.0-macOS-arm64.dmg"),
        QStringLiteral("Pixora-1.2.0-macOS-arm64.zip"),
        QStringLiteral("Pixora-1.2.0-Windows-x64.zip"),
        QStringLiteral("Pixora-1.2.0-Windows-x64-Setup.exe"),
    };
    const QString picked = pixora::UpdateChecker::selectUpdateAsset(full);
    QVERIFY(!picked.isEmpty());
#ifdef Q_OS_MACOS
    QCOMPARE(picked, QStringLiteral("Pixora-1.2.0-macOS-arm64.zip"));
#else
    QCOMPARE(picked, QStringLiteral("Pixora-1.2.0-Windows-x64.zip"));
#endif

    // 缺 zip 时回退 DMG（macOS）/ 空（Windows 安装器不用于热更新）
    const QStringList noZip = {
        QStringLiteral("Pixora-1.2.0-macOS-arm64.dmg"),
        QStringLiteral("Pixora-1.2.0-Windows-x64-Setup.exe"),
    };
    const QString fallback = pixora::UpdateChecker::selectUpdateAsset(noZip);
#ifdef Q_OS_MACOS
    QCOMPARE(fallback, QStringLiteral("Pixora-1.2.0-macOS-arm64.dmg"));
#else
    QVERIFY(fallback.isEmpty());
#endif

    // 完全没有平台资产：返回空
    QVERIFY(pixora::UpdateChecker::selectUpdateAsset(
                { QStringLiteral("other-platform.zip") }).isEmpty());
}

#include "tst_updatechecker.moc"
using namespace pixora;
