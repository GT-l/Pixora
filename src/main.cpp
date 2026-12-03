#include "AppController.h"
#include "PixoraTypes.h"
#include "SystemAppearance.h"
#include "SystemIconProvider.h"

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
#include <QUrl>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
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
    if (QQuickWindow *window = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0)))
        pixora::applyDarkAppearance(window);

    // 支持从命令行 / 访达「打开方式」直接传入照片或文件夹
    if (argc > 1) {
        const QFileInfo arg(QString::fromLocal8Bit(argv[1]));
        if (arg.exists()) {
            controller.openFolder(arg.isDir() ? arg.absoluteFilePath() : arg.absolutePath());
        }
    }

    return app.exec();
}
