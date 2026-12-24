#include "AppController.h"
#include "PixoraTypes.h"
#include "SystemAppearance.h"
#include "SystemIconProvider.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlEngine>
#include <QQmlContext>
#include <QNetworkProxyFactory>
#include <QQuickStyle>
#include <QQuickImageProvider>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QUrl>

namespace {
// C5：更新链路等关键日志落盘（GUI 程序在 Windows 下无控制台输出）。
// 追加写入 AppData/pixora-log.txt，超过 1MB 截断重启，避免无限膨胀。
void fileMessageHandler(QtMsgType type, const QMessageLogContext &context, const QString &message)
{
    const QString line = QStringLiteral("%1 [%2] %3\n")
        .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd hh:mm:ss.zzz")),
             QStringLiteral("IWWEF").mid(type, 1), message);

    if (type == QtDebugMsg || type == QtInfoMsg || type == QtWarningMsg
        || type == QtCriticalMsg || type == QtFatalMsg) {
        fprintf(stderr, "%s", qPrintable(line));
        fflush(stderr);
    }

    const QString dirPath = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (dirPath.isEmpty()) return;
    QDir().mkpath(dirPath);
    const QString logPath = QDir(dirPath).filePath(QStringLiteral("pixora-log.txt"));
    QFile log(logPath);
    QIODevice::OpenMode mode = QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text;
    if (QFileInfo(logPath).size() > 1024 * 1024) mode = QIODevice::WriteOnly | QIODevice::Text;  // 超限截断
    if (log.open(mode)) log.write(line.toUtf8());
}
} // namespace

int main(int argc, char *argv[])
{
    // 菜单栏必须显示在窗口内（与 Windows 一致）：Qt 6.8+ 的 QML MenuBar / Menu
    // 默认原生化，macOS 上菜单被搬到屏幕顶部系统菜单栏，窗口内看不到
    // 「文件 / 审阅 / 整理 / 帮助」那一行；下拉菜单也会丢失自定义主题。
    // 两个属性都必须在 QGuiApplication 构造前设置：
    //  - AA_DontUseNativeMenuBar：不把 QML MenuBar 交给系统菜单栏
    //  - AA_DontUseNativeMenuWindows：下拉/上下文菜单仍由 QML 绘制（主题一致）
    QGuiApplication::setAttribute(Qt::AA_DontUseNativeMenuBar, true);
    QGuiApplication::setAttribute(Qt::AA_DontUseNativeMenuWindows, true);
    QGuiApplication app(argc, argv);
    qInstallMessageHandler(fileMessageHandler);
    QCoreApplication::setOrganizationName(QStringLiteral("Pixora"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("pixora.app"));
    QCoreApplication::setApplicationName(QStringLiteral("Pixora"));
    QCoreApplication::setApplicationVersion(QStringLiteral(PIXORA_VERSION_STRING));

    // 应用图标：窗口 / 任务栏 / Dock 共用；macOS 打包后由 AppIcon.icns 提供 Finder 图标
    app.setWindowIcon(QIcon(QStringLiteral(":/images/AppIcon.png")));

    QQuickStyle::setStyle(QStringLiteral("Basic"));

    // 跟随系统代理：否则在需要代理的网络环境下，检查更新 / 下载更新全部失败
    QNetworkProxyFactory::setUseSystemConfiguration(true);

    qRegisterMetaType<pixora::PhotoRecord>("PhotoRecord");
    qRegisterMetaType<QVector<pixora::PhotoRecord>>("QVector<PhotoRecord>");
    qRegisterMetaType<pixora::ReviewSession>("ReviewSession");
    qRegisterMetaType<pixora::Error>("Error");

    pixora::AppController controller;

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("App"), &controller);
    engine.rootContext()->setContextProperty(QStringLiteral("AppVersion"),
                                             QStringLiteral(PIXORA_VERSION_STRING));

    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     []() { qFatal("QML 加载失败：main.qml 无法创建"); }, Qt::QueuedConnection);

    // 预览大图走 image provider：EXIF 方向已矫正、限幅解码 + 内存/磁盘缓存
    engine.addImageProvider(QStringLiteral("pixora"), controller.previewProvider());
    // 左侧目录用系统原生图标（macOS 蓝色文件夹 / Windows 资源管理器图标）
    engine.addImageProvider(QStringLiteral("sysicons"), new pixora::SystemIconProvider());

    engine.load(QUrl(QStringLiteral("qrc:/qml/main.qml")));
    if (engine.rootObjects().isEmpty())
        return -1;

    // 系统标题栏外观适配：标题栏与应用界面同色（macOS Dark Aqua / Windows DWM 深色）
#if defined(Q_OS_MACOS) || defined(Q_OS_WIN)
    if (QQuickWindow *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0)))
        pixora::applyDarkAppearance(window);
#endif

    // 支持从命令行 / 访达「打开方式」直接传入照片或文件夹
    if (argc > 1) {
        const QFileInfo arg(QString::fromLocal8Bit(argv[1]));
        if (arg.exists()) {
            controller.openFolder(arg.isDir() ? arg.absoluteFilePath() : arg.absolutePath());
        }
    }

    return app.exec();
}
