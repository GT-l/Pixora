#include "TestClasses.h"
#include "MacPlatformAdapter.h"
#include "WindowsPlatformAdapter.h"
#include "UpdateChecker.h"
#include "PlatformAdapter.h"

#include <QFile>
#include <QProcess>
#include <QTemporaryDir>
#include <QTest>

using namespace pixora;

namespace {
// 构造一个假的 .app bundle 目录（结构与真实包一致）。
// 注意：helper 返回 QString，失败时返回空串并由调用方断言，
// 不能在这里用 QVERIFY（其展开的 return; 在非 void 函数里非法）。
QString makeFakeMacBundle(const QString &parentDir)
{
    const QString bundle = QDir(parentDir).filePath(QStringLiteral("Pixora.app"));
    if (!QDir().mkpath(QDir(bundle).filePath(QStringLiteral("Contents/MacOS")))) return QString();
    if (!QDir().mkpath(QDir(bundle).filePath(QStringLiteral("Contents/Resources")))) return QString();
    const QString exePath = QDir(bundle).filePath(QStringLiteral("Contents/MacOS/Pixora"));
    QFile exe(exePath);
    if (!exe.open(QIODevice::WriteOnly)) return QString();
    exe.write("fake-macho");
    exe.close();
    QFile::setPermissions(exePath, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    QFile plist(QDir(bundle).filePath(QStringLiteral("Contents/Info.plist")));
    if (!plist.open(QIODevice::WriteOnly)) return QString();
    plist.write("<plist/>");
    plist.close();
    return bundle;
}

// 用 ditto 打 zip（保留 bundle 结构；unzip/其他方式可能破坏 .app 权限）
QString zipDirectory(const QString &dirToZip, const QString &zipPath)
{
    QProcess proc;
    proc.start(QStringLiteral("/usr/bin/ditto"),
               { QStringLiteral("-c"), QStringLiteral("-k"), QStringLiteral("--keepParent"),
                 dirToZip, zipPath });
    proc.waitForFinished(30000);
    return (proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0)
               ? QString()
               : QString::fromUtf8(proc.readAllStandardError());
}
} // namespace

void TestSelfUpdater::macScriptGenerated()
{
#ifdef Q_OS_MACOS
    QTemporaryDir work;
    QVERIFY(work.isValid());

    // 1. 造假 bundle 并打成 zip（模拟 Release 上的 macOS-arm64.zip）
    const QString bundle = makeFakeMacBundle(work.path());
    QVERIFY2(!bundle.isEmpty(), "makeFakeMacBundle failed");
    const QString zipPath = QDir(work.path()).filePath(QStringLiteral("Pixora-1.2.0-macOS-arm64.zip"));
    QVERIFY(zipDirectory(bundle, zipPath).isEmpty());
    QVERIFY(QFileInfo::exists(zipPath));

    // 2. 生成更新脚本（目标为另一个假 bundle 路径）
    const QString targetBundle = QDir(work.path()).filePath(QStringLiteral("target/Pixora.app"));
    const QString stagingRoot = QDir(work.path()).filePath(QStringLiteral("hotupdate"));
    QString stagedApp;
    const Error err = MacPlatformAdapter::buildUpdateScript(stagingRoot, zipPath, targetBundle, &stagedApp);
    QVERIFY2(!err, qPrintable(err.message()));

    // 3. staging 中应定位到解压出的 Pixora.app 且包含主程序
    QVERIFY(!stagedApp.isEmpty());
    QVERIFY(QFileInfo::exists(QDir(stagedApp).filePath(QStringLiteral("Contents/MacOS/Pixora"))));

    // 4. 脚本内容：目标路径、ad-hoc 重签、清隔离、重启应用缺一不可
    const QString scriptPath = QDir(stagingRoot).filePath(QStringLiteral("apply-update.sh"));
    QVERIFY(QFileInfo::exists(scriptPath));
    QFile scriptFileForRead(scriptPath);
    QVERIFY(scriptFileForRead.open(QIODevice::ReadOnly));
    const QString script = QString::fromUtf8(scriptFileForRead.readAll());
    QVERIFY(script.contains(QStringLiteral("TARGET=")));
    QVERIFY(script.contains(QFileInfo(targetBundle).fileName()));
    QVERIFY(script.contains(QStringLiteral("codesign")));
    QVERIFY(script.contains(QStringLiteral("xattr -cr")));
    QVERIFY(script.contains(QStringLiteral("/usr/bin/open")));
    QVERIFY(script.contains(QStringLiteral("pgrep")));
    QVERIFY(script.contains(QStringLiteral("rm -rf \"$TARGET\"")));
    QVERIFY(script.contains(QStringLiteral("cp -R \"$STAGED\" \"$TARGET\"")));
#else
    QSKIP("macOS-only test");
#endif
}

void TestSelfUpdater::macScriptRejectsDmg()
{
#ifdef Q_OS_MACOS
    QTemporaryDir work;
    QVERIFY(work.isValid());
    const QString dmg = QDir(work.path()).filePath(QStringLiteral("Pixora-1.2.0-macOS-arm64.dmg"));
    QFile f(dmg);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("fake-dmg");
    f.close();

    const QString target = QDir(work.path()).filePath(QStringLiteral("t/Pixora.app/Contents/MacOS/Pixora"));
    QString stagedApp;
    const Error err = MacPlatformAdapter::buildUpdateScript(
        QDir(work.path()).filePath(QStringLiteral("hot")), dmg, target, &stagedApp);
    QVERIFY(err);  // 非零 Error = 失败
    QVERIFY(err.message().contains(QStringLiteral("zip")));
#else
    QSKIP("macOS-only test");
#endif
}

void TestSelfUpdater::macScriptRejectsBadTarget()
{
#ifdef Q_OS_MACOS
    QTemporaryDir work;
    QVERIFY(work.isValid());
    const QString bundle = makeFakeMacBundle(work.path());
    QVERIFY2(!bundle.isEmpty(), "makeFakeMacBundle failed");
    const QString zipPath = QDir(work.path()).filePath(QStringLiteral("update.zip"));
    QVERIFY(zipDirectory(bundle, zipPath).isEmpty());

    // 目标不是 .app bundle（如裸二进制）必须被拒绝
    const QString bareTarget = QDir(work.path()).filePath(QStringLiteral("build/bin/Pixora"));
    QString stagedApp;
    const Error err = MacPlatformAdapter::buildUpdateScript(
        QDir(work.path()).filePath(QStringLiteral("hot")), zipPath, bareTarget, &stagedApp);
    QVERIFY(err);
    QVERIFY(err.message().contains(QStringLiteral(".app")));
#else
    QSKIP("macOS-only test");
#endif
}

void TestSelfUpdater::macScriptRejectsBrokenZip()
{
#ifdef Q_OS_MACOS
    QTemporaryDir work;
    QVERIFY(work.isValid());

    // zip 里没有 Pixora.app：必须明确报「包损坏」而不是静默成功
    const QString junkDir = QDir(work.path()).filePath(QStringLiteral("junk"));
    QDir().mkpath(junkDir);
    QFile f(QDir(junkDir).filePath(QStringLiteral("readme.txt")));
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("not an app");
    f.close();
    const QString zipPath = QDir(work.path()).filePath(QStringLiteral("broken.zip"));
    QVERIFY(zipDirectory(junkDir, zipPath).isEmpty());

    const QString target = QDir(work.path()).filePath(QStringLiteral("t/Pixora.app/Contents/MacOS/Pixora"));
    QString stagedApp;
    const Error err = MacPlatformAdapter::buildUpdateScript(
        QDir(work.path()).filePath(QStringLiteral("hot")), zipPath, target, &stagedApp);
    QVERIFY(err);
    QVERIFY(err.message().contains(QStringLiteral("Pixora.app")));
#else
    QSKIP("macOS-only test");
#endif
}

void TestSelfUpdater::macScriptEscapePaths()
{
#ifdef Q_OS_MACOS
    QTemporaryDir work;
    QVERIFY(work.isValid());
    // 目录名含单引号：脚本必须正确转义，否则替换目标路径会出错
    const QString quotedDir = QDir(work.path()).filePath(QStringLiteral("gt's mac"));
    QDir().mkpath(quotedDir);
    const QString bundle = makeFakeMacBundle(quotedDir);
    QVERIFY2(!bundle.isEmpty(), "makeFakeMacBundle failed");
    const QString zipPath = QDir(quotedDir).filePath(QStringLiteral("update.zip"));
    QVERIFY(zipDirectory(bundle, zipPath).isEmpty());

    const QString targetBundle = QDir(quotedDir).filePath(QStringLiteral("t/Pixora.app"));
    QString stagedApp;
    const Error err = MacPlatformAdapter::buildUpdateScript(
        QDir(quotedDir).filePath(QStringLiteral("hot")), zipPath, targetBundle, &stagedApp);
    QVERIFY2(!err, qPrintable(err.message()));

    QFile escapeRead(QDir(QDir(quotedDir).filePath(QStringLiteral("hot"))).filePath(QStringLiteral("apply-update.sh")));
    QVERIFY(escapeRead.open(QIODevice::ReadOnly));
    const QString script = QString::fromUtf8(escapeRead.readAll());
    QVERIFY(script.contains(QStringLiteral("'\\''")));  // 单引号转义片段
#else
    QSKIP("macOS-only test");
#endif
}

void TestSelfUpdater::winScriptGenerated()
{
#ifdef Q_OS_WIN
    QTemporaryDir work;
    QVERIFY(work.isValid());

    // 1. 造假安装目录（含 Pixora.exe）与新版本 zip
    const QString appDir = QDir(work.path()).filePath(QStringLiteral("install"));
    QDir().mkpath(appDir);
    QFile oldExe(QDir(appDir).filePath(QStringLiteral("Pixora.exe")));
    QVERIFY(oldExe.open(QIODevice::WriteOnly));
    oldExe.write("old");
    oldExe.close();

    const QString stagedDir = QDir(work.path()).filePath(QStringLiteral("newver/Pixora"));
    QDir().mkpath(stagedDir);
    QFile newExe(QDir(stagedDir).filePath(QStringLiteral("Pixora.exe")));
    QVERIFY(newExe.open(QIODevice::WriteOnly));
    newExe.write("new");
    newExe.close();

    const QString zipPath = QDir(work.path()).filePath(QStringLiteral("Pixora-1.2.0-Windows-x64.zip"));
    QProcess zip;
    zip.start(QStringLiteral("powershell.exe"),
              { QStringLiteral("-NoProfile"), QStringLiteral("-Command"),
                QStringLiteral("Compress-Archive -Path %1 -DestinationPath %2 -Force")
                    .arg(QDir::toNativeSeparators(QDir(work.path()).filePath(QStringLiteral("newver"))),
                         QDir::toNativeSeparators(zipPath)) });
    QVERIFY(zip.waitForFinished(60000));
    QCOMPARE(zip.exitCode(), 0);

    // 2. 生成脚本
    const QString stagingRoot = QDir(work.path()).filePath(QStringLiteral("hotupdate"));
    QString stagedRoot;
    const Error err = WindowsPlatformAdapter::buildUpdateScript(stagingRoot, zipPath, appDir, &stagedRoot);
    QVERIFY2(!err, qPrintable(err.message()));
    QVERIFY(QFileInfo::exists(QDir(stagedRoot).filePath(QStringLiteral("Pixora.exe"))));

    // 3. 脚本内容：等待退出、覆盖安装目录、重启
    QFile winScriptRead(QDir(stagingRoot).filePath(QStringLiteral("apply-update.ps1")));
    QVERIFY(winScriptRead.open(QIODevice::ReadOnly));
    const QString script = QString::fromUtf8(winScriptRead.readAll());
    QVERIFY(script.contains(QStringLiteral("Get-Process -Name Pixora")));
    QVERIFY(script.contains(QStringLiteral("WaitForExit")));
    QVERIFY(script.contains(QStringLiteral("Copy-Item")));
    QVERIFY(script.contains(QStringLiteral("Start-Process")));
#else
    QSKIP("Windows-only test");
#endif
}

void TestSelfUpdater::winScriptRejectsBadTarget()
{
#ifdef Q_OS_WIN
    QTemporaryDir work;
    QVERIFY(work.isValid());

    // 构造一个「合法 zip 但里面没有 Pixora.exe」的更新包：
    // 必须明确报「未找到 Pixora.exe」，而不是静默成功。
    const QString junkDir = QDir(work.path()).filePath(QStringLiteral("junk"));
    QDir().mkpath(junkDir);
    QFile txt(QDir(junkDir).filePath(QStringLiteral("readme.txt")));
    QVERIFY(txt.open(QIODevice::WriteOnly));
    txt.write("not an app");
    txt.close();
    const QString zipPath = QDir(work.path()).filePath(QStringLiteral("broken.zip"));
    QProcess zip;
    zip.start(QStringLiteral("powershell.exe"),
              { QStringLiteral("-NoProfile"), QStringLiteral("-Command"),
                QStringLiteral("Compress-Archive -Path %1 -DestinationPath %2 -Force")
                    .arg(QDir::toNativeSeparators(junkDir),
                         QDir::toNativeSeparators(zipPath)) });
    QVERIFY(zip.waitForFinished(60000));
    QCOMPARE(zip.exitCode(), 0);

    // 目标目录必须含 Pixora.exe（合法安装目录），让校验走到「staging 内容」分支
    const QString appDir = QDir(work.path()).filePath(QStringLiteral("install"));
    QDir().mkpath(appDir);
    QFile exe(QDir(appDir).filePath(QStringLiteral("Pixora.exe")));
    QVERIFY(exe.open(QIODevice::WriteOnly));
    exe.write("old");
    exe.close();

    QString stagedRoot;
    const Error err = WindowsPlatformAdapter::buildUpdateScript(
        QDir(work.path()).filePath(QStringLiteral("hot")), zipPath, appDir, &stagedRoot);
    QVERIFY2(err, qPrintable(QStringLiteral("expected failure, got: ") + err.message()));
    QVERIFY(err.message().contains(QStringLiteral("Pixora.exe")));
#else
    QSKIP("Windows-only test");
#endif
}

void TestSelfUpdater::devRunNotSupported()
{
    // 开发/测试二进制不在 .app bundle 内运行：热更新必须显式声明不可用，
    // UI 据此降级为「打开安装包手动安装」。
#ifdef Q_OS_MACOS
    QCOMPARE(PlatformAdapter::instance().hotUpdateSupported(), false);
#else
    QSKIP("macOS-only assertion");
#endif
}

#include "tst_selfupdater.moc"
