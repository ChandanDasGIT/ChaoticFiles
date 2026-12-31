#include "thumbnailprovider.h"

#include "albumart/albumart.h"
#include "pathbar/pathbar.h"
#include "thumbnails/thumbnails.h"
#ifdef Q_OS_ANDROID
#include "androidmedia.h"
#endif

#include <QBuffer>
#include <QFile>
#include <QImage>
#include <QImageReader>
#include <QPainter>
#include <QQuickTextureFactory>
#include <QRunnable>
#include <QTemporaryDir>
#include <QUrl>
#include <atomic>

namespace {

constexpr int kCacheSize = 256;           // the "large" size of the shared cache
constexpr int kMaxThreads = 4;
constexpr qint64 kMaxImageBytes = 200 * 1024 * 1024;
constexpr auto kTile = "tile-";           // before the kind: cut to a square with round corners
constexpr qreal kTileCorner = 0.32;
constexpr qreal kArtCorner = 0.1;         // album art's round corners, as a part of its shorter side

QImage withRoundCorners(const QImage& image, qreal corner = kArtCorner)
{
    QImage rounded(image.size(), QImage::Format_ARGB32_Premultiplied);
    rounded.fill(Qt::transparent);
    const qreal radius = qMin(image.width(), image.height()) * corner;
    QPainter painter(&rounded);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(image);
    painter.drawRoundedRect(image.rect(), radius, radius);
    return rounded;
}

// asks for the small size while decoding, which for a JPEG is many times quicker than shrinking it afterwards
QImage readScaled(QImageReader& reader)
{
    reader.setAutoTransform(true);
    const QSize size = reader.size();
    if (size.isValid() && qMax(size.width(), size.height()) > kCacheSize)
        reader.setScaledSize(size.scaled(kCacheSize, kCacheSize, Qt::KeepAspectRatio));
    return reader.read();
}

QImage albumArt(const QString& path, bool* tryProgram)
{
    const AlbumArt::Found found = AlbumArt::read(path.toStdString());
    *tryProgram = !found.understood;
    if (!found.picture.empty()) {
        QByteArray bytes = QByteArray::fromRawData(found.picture.data(), static_cast<qsizetype>(found.picture.size()));
        QBuffer buffer(&bytes);
        buffer.open(QIODevice::ReadOnly);
        QImageReader reader(&buffer);
        QImage image = readScaled(reader);
        if (!image.isNull()) return image;
        *tryProgram = true;                       // stored in a way Qt can't read
        return {};
    }
    if (*tryProgram) return {};

    const std::string cover = AlbumArt::coverBeside(path.toStdString());
    if (cover.empty()) return {};
    QImageReader reader(QString::fromStdString(cover));
    return readScaled(reader);
}

QImage makeThumbnail(const QString& kind, const QString& path, const std::atomic<bool>& cancelled)
{
    if (kind == QLatin1String("image")) {
        if (QFile(path).size() > kMaxImageBytes) return {};
        QImageReader reader(path);
        return readScaled(reader);
    }
    if (kind == QLatin1String("audio")) {
        bool tryProgram = false;
        const QImage image = albumArt(path, &tryProgram);
        if (!tryProgram) return image;
    }

#ifdef Q_OS_ANDROID
    if (kind == QLatin1String("video")) return AndroidMedia::videoFrame(path, kCacheSize, [&cancelled] { return cancelled.load(); });
    if (kind == QLatin1String("pdf")) {
        const PdfFile file = AndroidMedia::pdf(path);
        return file.pages.empty() ? QImage() : AndroidMedia::pdfPage(path, 1, QSizeF(file.pages[0].width, file.pages[0].height)
                                                                                  .scaled(kCacheSize, kCacheSize, Qt::KeepAspectRatio).toSize());
    }
    const QImage cover = AndroidMedia::cover(path);
    return cover.isNull() ? cover : cover.scaled(kCacheSize, kCacheSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
#else
    QTemporaryDir folder;
    if (!folder.isValid()) return {};
    const QString output = folder.filePath(QStringLiteral("thumbnail.png"));
    const bool made = Thumbnails::generate(path.toStdString(), kind.toStdString(), output.toStdString(), kCacheSize,
                                           [&cancelled] { return cancelled.load(); });
    return made ? QImage(output) : QImage();
#endif
}

class ThumbnailResponse : public QQuickImageResponse, public QRunnable {
public:
    ThumbnailResponse(const QString& id, const QSize& requestedSize)
        : m_kind(id.section(QLatin1Char('/'), 0, 0))
        , m_path(QUrl::fromPercentEncoding(id.section(QLatin1Char('/'), 1).section(QLatin1Char('#'), 0, 0).toUtf8()))
        , m_requested(requestedSize)
    {
        setAutoDelete(false);
        m_tile = m_kind.startsWith(QLatin1String(kTile));
        if (m_tile) m_kind.remove(0, static_cast<int>(qstrlen(kTile)));
    }

    QQuickTextureFactory* textureFactory() const override { return QQuickTextureFactory::textureFactoryForImage(m_image); }
    void cancel() override { m_cancelled = true; }

    void run() override
    {
        if (!m_cancelled) m_image = load();
        if (m_tile) {
            if (!m_image.isNull()) m_image = tile(m_image);
            emit finished();
            return;
        }
        if (m_requested.isValid() && !m_image.isNull())
            m_image = m_image.scaled(m_requested, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        if (m_kind == QLatin1String("audio") && !m_image.isNull()) m_image = withRoundCorners(m_image);
        emit finished();
    }

private:
    QImage tile(const QImage& image) const
    {
        const int side = m_requested.isValid() ? m_requested.width() : kCacheSize;
        const QImage filled = image.scaled(side, side, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
        return withRoundCorners(filled.copy((filled.width() - side) / 2, (filled.height() - side) / 2, side, side), kTileCorner);
    }

    QImage load()
    {
        const std::string path = m_path.toStdString();
        const auto changed = Thumbnails::changedAt(path, m_kind.toStdString());
        if (!changed) return {};
        const QString mtime = QString::number(*changed);

        const QString cachePath = QString::fromStdString(Thumbnails::cachePath(path));
        QImage cached(cachePath);
        if (!cached.isNull() && cached.text(QStringLiteral("Thumb::MTime")) == mtime) return cached;

        // most folders of music have songs without art: one try each, or scrolling would keep starting ffmpeg
        const bool isAudio = m_kind == QLatin1String("audio");
        const QString failPath = QString::fromStdString(Thumbnails::failPath(path));
        if (isAudio && QImage(failPath).text(QStringLiteral("Thumb::MTime")) == mtime) return {};

        const std::string source = Thumbnails::source(path, m_kind.toStdString(), [this] { return m_cancelled.load(); });
        if (source.empty()) return {};
        QImage image = makeThumbnail(m_kind, QString::fromStdString(source), m_cancelled);
        if (image.isNull()) {
            if (isAudio && !m_cancelled && Thumbnails::canMakeAlbumArt() && Thumbnails::ensureCacheFolder()) {
                QImage note(1, 1, QImage::Format_ARGB32);
                note.fill(Qt::transparent);
                note.setText(QStringLiteral("Thumb::MTime"), mtime);
                note.save(failPath, "PNG");
            }
            return image;
        }

        image.setText(QStringLiteral("Thumb::URI"), QString::fromStdString(PathBar::fileUrl(path)));
        image.setText(QStringLiteral("Thumb::MTime"), mtime);
        if (Thumbnails::ensureCacheFolder()) {
            const QString temporary = cachePath + QStringLiteral(".part");
            if (image.save(temporary, "PNG")) {
                QFile::remove(cachePath);
                QFile::rename(temporary, cachePath);
            }
        }
        return image;
    }

    QString m_kind;
    QString m_path;
    QSize m_requested;
    bool m_tile = false;
    QImage m_image;
    std::atomic<bool> m_cancelled {false};
};

} // namespace

ThumbnailProvider::ThumbnailProvider()
{
    m_pool.setMaxThreadCount(kMaxThreads);
}

QQuickImageResponse* ThumbnailProvider::requestImageResponse(const QString& id, const QSize& requestedSize)
{
    auto* response = new ThumbnailResponse(id, requestedSize);
    m_pool.start(response);
    return response;
}
