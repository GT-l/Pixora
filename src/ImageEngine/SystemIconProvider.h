#pragma once

#include <QQuickImageProvider>
#include <QHash>
#include <QImage>

namespace pixora {

// 平台原生系统图标（各平台单独实现）：
// - macOS：NSWorkspace 真实系统图标（蓝色文件夹、房子、下载、磁盘等）
// - Windows：SHGetFileInfo 资源管理器图标
QImage nativeSystemIcon(const QString &kind);

// 系统图标 Provider：image://sysicons/<kind>
class SystemIconProvider : public QQuickImageProvider
{
public:
    explicit SystemIconProvider();

    QImage requestImage(const QString &id, QSize *size,
                        const QSize &requestedSize) override;

private:
    QHash<QString, QImage> m_cache;
};

} // namespace pixora
