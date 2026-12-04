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

void TestUpdateChecker::versionCompareExtended()
{
    using pixora::UpdateChecker;
    // C4 边界：两位数版本号比较（1.10 > 1.9，字符串比较会误判）
    QVERIFY(UpdateChecker::isNewer(QStringLiteral("1.10.0"), QStringLiteral("1.9.9")));
    QVERIFY(!UpdateChecker::isNewer(QStringLiteral("1.9.9"), QStringLiteral("1.10.0")));
    // v 前缀与预发布后缀统一走 normalizeTagVersion
    QVERIFY(UpdateChecker::isNewer(QStringLiteral("v1.5.0"), QStringLiteral("1.4.9")));
    QVERIFY(UpdateChecker::isNewer(QStringLiteral("1.5.0-rc.1"), QStringLiteral("1.4.9")));
    // 同主干版本的预发布不触发升级（1.4.3-rc.1 不新于 1.4.3）
    QVERIFY(!UpdateChecker::isNewer(QStringLiteral("1.4.3-rc.1"), QStringLiteral("1.4.3")));
    // 同版本不同构建号（重传资产）：不判定为新版本
    QVERIFY(!UpdateChecker::isNewer(QStringLiteral("1.4.3+build2"), QStringLiteral("1.4.3")));
}

void TestUpdateChecker::tagNormalization()
{
    using pixora::UpdateChecker;
    QCOMPARE(UpdateChecker::normalizeTagVersion(QStringLiteral("v1.5.0")),
             QStringLiteral("1.5.0"));
    QCOMPARE(UpdateChecker::normalizeTagVersion(QStringLiteral("V1.5.0")),
             QStringLiteral("1.5.0"));
    QCOMPARE(UpdateChecker::normalizeTagVersion(QStringLiteral("1.5.0-rc.1")),
             QStringLiteral("1.5.0"));
    QCOMPARE(UpdateChecker::normalizeTagVersion(QStringLiteral("1.5.0+build.2")),
             QStringLiteral("1.5.0"));
    QCOMPARE(UpdateChecker::normalizeTagVersion(QStringLiteral("1.4.3")),
             QStringLiteral("1.4.3"));
    // 全后缀 tag：主干为空 → 返回空（调用方按"缺版本号"处理）
    QVERIFY(UpdateChecker::normalizeTagVersion(QStringLiteral("nightly")).isEmpty());
}

#include "tst_updatechecker.moc"
using namespace pixora;
