#include "FileScanner.h"
#include "ExifReader.h"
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
    m_watcher = new QFutureWatcher<QVector<PhotoRecord>>(this);
    connect(m_watcher, &QFutureWatcher<QVector<PhotoRecord>>::finished, this, [this]() {
        const QVector<PhotoRecord> result = m_watcher->result();
        // 取消时 QFutureWatcher 仍会 finished；通过 future 状态区分
        if (m_watcher->future().isCanceled()) {
            emit cancelled();
            return;
        }
        const int skipped = m_emptySkipped ? *m_emptySkipped : 0;
        if (skipped > 0) emit emptyFilesSkipped(skipped);
        emit finished(result, Error::ok());
    });
}

FileScanner::~FileScanner()
{
    cancel();
}

QStringList FileScanner::supportedExtensions()
{
    static const QStringList exts = {
        QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("png"),
        QStringLiteral("heic"), QStringLiteral("heif"), QStringLiteral("tif"),
        QStringLiteral("tiff"), QStringLiteral("webp"), QStringLiteral("gif"),
        QStringLiteral("bmp"), QStringLiteral("dng"), QStringLiteral("cr2"),
        QStringLiteral("cr3"), QStringLiteral("nef"), QStringLiteral("arw"),
        QStringLiteral("raf"),
        // v1.5.0：奥林巴斯 ORF 等此前完全不被扫描（supportedExtensions 是唯一的入库白名单，
        // 缺后缀 = 文件根本不出现在列表里，用户看到的就是「不支持该相机的 RAW」）。
        // 这里的清单必须与 RawMetadata::isRawSuffix / PixoraTypes::isRawFormat 保持一致。
        QStringLiteral("orf"), QStringLiteral("rw2"), QStringLiteral("pef"),
        QStringLiteral("srw"), QStringLiteral("crw"), QStringLiteral("nrw")
    };
    return exts;
}

QString FileScanner::extensionFormat(const QString &suffix)
{
    const QString s = suffix.toLower();
    if (s == QStringLiteral("jpg") || s == QStringLiteral("jpeg")) return QStringLiteral("JPEG");
    if (s == QStringLiteral("tif") || s == QStringLiteral("tiff")) return QStringLiteral("TIFF");
    if (s == QStringLiteral("heif")) return QStringLiteral("HEIC");
    return s.toUpper();
}

QString FileScanner::fileIdentity(const QString &absolutePath)
{
    const QFileInfo fi(absolutePath);
    const QString normalized = QDir::cleanPath(fi.absoluteFilePath()).toLower();
    const QString seed = QStringLiteral("%1|%2|%3")
                             .arg(normalized)
                             .arg(fi.size())
                             .arg(fi.lastModified().toMSecsSinceEpoch());
    return QString::fromLatin1(QCryptographicHash::hash(seed.toUtf8(), QCryptographicHash::Sha1).toHex());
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
    m_currentPath = folderPath;
    // Qt 6 的 QtConcurrent::run 使用函子形式，捕获快照避免跨线程访问 this 状态
    const QString capturedPath = folderPath;
    const bool capturedRecursive = recursive;
    m_emptySkipped = std::make_shared<int>(0);
    const std::shared_ptr<int> skipped = m_emptySkipped;
    QFuture<QVector<PhotoRecord>> future = QtConcurrent::run(
        [this, capturedPath, capturedRecursive, skipped]() {
            return doScan(capturedPath, capturedRecursive, skipped.get());
        });
    m_watcher->setFuture(future);
}

void FileScanner::cancel()
{
    if (m_watcher->isRunning()) {
        m_watcher->cancel();
        m_watcher->waitForFinished();
    }
}

bool FileScanner::isRunning() const
{
    return m_watcher->isRunning();
}

QVector<PhotoRecord> FileScanner::doScan(const QString &folderPath, bool recursive, int *emptySkipped) const
{
    QVector<PhotoRecord> out;
    QSet<QString> seen;
    const QDir dir(folderPath);
    if (!dir.exists()) return out;
    collect(dir, recursive, out, seen, emptySkipped);
    return out;
}

void FileScanner::collect(const QDir &dir, bool recursive, QVector<PhotoRecord> &out, QSet<QString> &seen,
                          int *emptySkipped) const
{
    const QStringList nameFilters = []() {
        QStringList filters;
        for (const QString &ext : supportedExtensions())
            filters << QStringLiteral("*.%1").arg(ext);
        return filters;
    }();

    QDirIterator it(dir.absolutePath(), nameFilters,
                    QDir::Files | QDir::Readable | QDir::NoSymLinks,
                    recursive ? QDirIterator::Subdirectories : QDirIterator::NoIteratorFlags);

    while (it.hasNext()) {
        if (m_watcher && m_watcher->future().isCanceled())
            return;
        it.next();
        const QFileInfo fi = it.fileInfo();
        const QString canonical = QDir::cleanPath(fi.absoluteFilePath());
        if (seen.contains(canonical)) continue;   // 文件身份去重
        seen.insert(canonical);

        // 0 字节文件必定无法解析（传输/导出中断留下的坏文件），直接跳过并计数，
        // 避免它们在网格里长期显示「无法解码」误导用户（v1.4.8）
        if (fi.size() <= 0) {
            if (emptySkipped) ++(*emptySkipped);
            qWarning() << "跳过空文件（0 字节，无法解析）：" << canonical;
            continue;
        }

        PhotoRecord p;
        p.id = fileIdentity(fi.absoluteFilePath());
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
        out.push_back(p);
    }
}

} // namespace pixora
