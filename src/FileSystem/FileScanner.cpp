#include "FileScanner.h"
#include "XmpMetadata.h"
#include "ExifReader.h"
#include "PhotoFormats.h"
#include "RawMetadata.h"

#include <QCryptographicHash>
#include <QDebug>
#include <QDirIterator>
#include <QFileInfo>
#include <QImageIOHandler>
#include <QImageReader>
#include <QStandardPaths>
#include <QtConcurrent/QtConcurrent>

namespace pixora {

FileScanner::FileScanner(QObject *parent)
    : QObject(parent)
{
}

FileScanner::~FileScanner()
{
    cancel();
}

QStringList FileScanner::supportedExtensions()
{
    // v1.7：扫描白名单 / RAW 后缀 / RAW 角标三处共用 PhotoFormats 唯一清单，
    // 杜绝「哈苏 3FR/FFF 或某厂商 RAW 根本没有入库」的漏后缀问题。
    return formats::supportedSuffixes();
}

QString FileScanner::extensionFormat(const QString &suffix)
{
    const QString s = suffix.toLower();
    if (s == QStringLiteral("jpg") || s == QStringLiteral("jpeg")) return QStringLiteral("JPEG");
    if (s == QStringLiteral("tif") || s == QStringLiteral("tiff")) return QStringLiteral("TIFF");
    if (s == QStringLiteral("heif")) return QStringLiteral("HEIC");
    return s.toUpper();
}

static QString identityFor(const QFileInfo &fi)
{
    const QString normalized = QDir::cleanPath(fi.absoluteFilePath()).toLower();
    const QString seed = QStringLiteral("%1|%2|%3")
                             .arg(normalized)
                             .arg(fi.size())
                             .arg(fi.lastModified().toMSecsSinceEpoch());
    return QString::fromLatin1(QCryptographicHash::hash(seed.toUtf8(), QCryptographicHash::Sha1).toHex());
}

QString FileScanner::fileIdentity(const QString &absolutePath)
{
    return identityFor(QFileInfo(absolutePath));
}

bool FileScanner::isTccProtectedFolder(const QString &path)
{
#ifdef Q_OS_MACOS
    static const QStringList protectedRoots = []() {
        QStringList roots;
        roots << QStandardPaths::writableLocation(QStandardPaths::DesktopLocation)
              << QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)
              << QStandardPaths::writableLocation(QStandardPaths::DownloadLocation)
              << QDir::homePath() + QStringLiteral("/Library/Mobile Documents");
        return roots;
    }();

    const QString normalized = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
    for (const QString &root : protectedRoots) {
        if (root.isEmpty()) continue;
        const QString r = QDir::cleanPath(QFileInfo(root).absoluteFilePath());
        if (normalized == r || normalized.startsWith(r + QLatin1Char('/')))
            return true;
    }
    return false;
#else
    Q_UNUSED(path)
    return false;
#endif
}

void FileScanner::scan(const QString &folderPath, bool recursive)
{
    cancel();
    // 工作线程不持有 this。旧任务只消费自己的取消标记，不等待 I/O 或发布过期结果。
    auto token = std::make_shared<std::atomic_bool>(false);
    m_cancel = token;
    auto skipped = std::make_shared<int>(0);
    auto *watcher = new QFutureWatcher<QVector<PhotoRecord>>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, token, skipped]() {
        watcher->deleteLater();
        if (token != m_cancel) return;
        m_cancel.reset();
        if (token->load()) {
            emit cancelled();
            return;
        }
        if (*skipped > 0) emit emptyFilesSkipped(*skipped);
        emit finished(watcher->result(), Error::ok());
    });
    watcher->setFuture(QtConcurrent::run([folderPath, recursive, token, skipped]() {
        return doScan(folderPath, recursive, *skipped, *token);
    }));
}

void FileScanner::cancel()
{
    if (m_cancel) m_cancel->store(true);
}

bool FileScanner::isRunning() const
{
    return m_cancel && !m_cancel->load();
}

QVector<PhotoRecord> FileScanner::doScan(const QString &folderPath, bool recursive,
                                          int &emptySkipped, const std::atomic_bool &cancelled)
{
    QVector<PhotoRecord> out;
    QSet<QString> seen;
    const QDir dir(folderPath);
    if (cancelled.load() || !dir.exists()) return out;
    const QStringList nameFilters = []() {
        QStringList filters;
        for (const QString &ext : supportedExtensions())
            filters << QStringLiteral("*.%1").arg(ext);
        return filters;
    }();

    QDirIterator it(dir.absolutePath(), nameFilters,
                    QDir::Files | QDir::Readable | QDir::NoSymLinks,
                    recursive ? QDirIterator::Subdirectories : QDirIterator::NoIteratorFlags);

    while (!cancelled.load() && it.hasNext()) {
        it.next();
        const QFileInfo fi = it.fileInfo();
        const QString canonical = QDir::cleanPath(fi.absoluteFilePath());
        if (seen.contains(canonical)) continue;   // 文件身份去重
        seen.insert(canonical);

        // 0 字节文件必定无法解析（传输/导出中断留下的坏文件），直接跳过并计数，
        // 避免它们在网格里长期显示「无法解码」误导用户（v1.4.8）
        if (fi.size() <= 0) {
            ++emptySkipped;
            qWarning() << "跳过空文件（0 字节，无法解析）：" << canonical;
            continue;
        }

        PhotoRecord p;
        p.id = identityFor(fi);
        p.path = canonical;
        p.fileName = fi.fileName();
        p.format = extensionFormat(fi.suffix());
        p.fileSize = fi.size();
        p.modified = fi.lastModified();
        p.captured = fi.birthTime().isValid() ? fi.birthTime() : fi.lastModified();
        // 只读取图片头拿尺寸，不解码整张图；不支持的格式保持 0×0
        QImageReader reader(fi.absoluteFilePath());
        QSize size = reader.size();
        // v1.4.9：部分非常规 JPEG/PNG 的 size() 读不出，但 read() 能解码。
        // 尺寸只在扫描时写入一次，若此处留 0 则数据库里永久是 0×0
        // （预览面板「详细信息」显示「无法读取」，用户以为文件信息丢失）。
        // 用「仅取尺寸」的轻量 read 兜底，避免永久 0 尺寸；失败才放弃。
        int headerOrientation = 0;
        if (!size.isValid() && !RawMetadata::isRawSuffix(fi.suffix())) {
            QImageReader probe(fi.absoluteFilePath());
            probe.setAutoTransform(false);
            const QImage decoded = probe.read();
            if (!decoded.isNull()) size = decoded.size();
        }
        // 最后一道兜底：14/16 位 JPEG、缺 ImageLength 的 TIFF，QImageReader 的
        // size()/read() 都失败，但文件头里的 SOF/IFD 尺寸有效。缺了这一步就会出现
        // 「EXIF 有内容、文件信息永远 0×0（无法读取）」（v1.5.3 修复）。
        // RAW 不走这条：RawMetadata 的 IFD0/Exif 尺寸更权威，且它自己处理方向；
        // 混用会让方向 6 的照片交换两次宽高（v1.5.3 回归测试锁死）。
        if (!size.isValid() && !RawMetadata::isRawSuffix(fi.suffix())) {
            size = ExifReader::pixelSize(fi.absoluteFilePath(), &headerOrientation);
        }
        if (size.isValid()) {
            // EXIF 方向为 90°/270° 时，显示尺寸需要交换宽高，否则竖拍照片会显示成横的
            const QImageIOHandler::Transformations t = reader.transformation();
            const bool rotated = t.testFlag(QImageIOHandler::TransformationRotate90)
                              || t.testFlag(QImageIOHandler::TransformationRotate270)
                              || (headerOrientation >= 5 && headerOrientation <= 8);
            p.width = rotated ? size.height() : size.width();
            p.height = rotated ? size.width() : size.height();
        } else if (RawMetadata::isRawSuffix(fi.suffix())) {
            // RAW：Qt 图像插件读不出尺寸/方向，走 RAW 头解析（IFD0 或内嵌 JPEG SOF）
            const RawMetadata::QuickInfo info = RawMetadata::quickInfo(fi.absoluteFilePath());
            if (info.pixelSize.isValid()) {
                const bool rotated = RawMetadata::orientationSwapsDimensions(info.orientation);
                p.width = rotated ? info.pixelSize.height() : info.pixelSize.width();
                p.height = rotated ? info.pixelSize.width() : info.pixelSize.height();
            }
        }
        if (cancelled.load()) break;
        const auto meta = XmpMetadata::read(p.path);
        if (meta.found) {
            p.rating = meta.rating;
            p.colorLabel = meta.color;
            p.reviewState = meta.state;
        }
        out.push_back(p);
    }
    return out;
}

} // namespace pixora
