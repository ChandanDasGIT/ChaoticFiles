#include "previewimageprovider.h"

#include "albumart/albumart.h"
#include "preview/pdfpages.h"
#include "thumbnails/thumbnails.h"

#include <QImage>
#include <QQuickTextureFactory>
#include <QRunnable>
#include <QTemporaryDir>
#include <QUrl>
#include <atomic>

namespace {

constexpr int kMaxThreads = 3;
constexpr int kCoverSize = 1024;          // for a cover only another program can read

QImage fromBytes(const std::string& bytes)
{
    return QImage::fromData(reinterpret_cast<const uchar*>(bytes.data()), static_cast<int>(bytes.size()));
}

class PreviewResponse : public QQuickImageResponse, public QRunnable {
public:
    PreviewResponse(const QString& id, const QSize& size)
        : m_kind(id.section(QLatin1Char('/'), 0, 0))
        , m_page(id.section(QLatin1Char('/'), 1, 1).toInt())
        , m_path(QUrl::fromPercentEncoding(id.section(QLatin1Char('/'), 2).toUtf8()).toStdString())
        , m_size(size)
    {
        setAutoDelete(false);
    }

    QQuickTextureFactory* textureFactory() const override { return QQuickTextureFactory::textureFactoryForImage(m_image); }
    void cancel() override { m_cancelled = true; }

    void run() override
    {
        if (!m_cancelled) m_image = m_kind == QLatin1String("pdf") ? page() : cover();
        emit finished();
    }

private:
    QImage page() const
    {
        return fromBytes(PdfPages::picture(m_path, m_page, m_size.width(), m_size.height(), [this] { return m_cancelled.load(); }));
    }

    QImage cover() const
    {
        const QImage stored = fromBytes(AlbumArt::read(m_path).picture);
        if (!stored.isNull()) return stored;
        const std::string file = AlbumArt::coverBeside(m_path);
        const QImage beside = file.empty() ? QImage() : QImage(QString::fromStdString(file));
        if (!beside.isNull()) return beside;

        QTemporaryDir folder;
        const QString output = folder.filePath(QStringLiteral("cover.png"));
        const bool made = folder.isValid() && Thumbnails::generate(m_path, "audio", output.toStdString(), kCoverSize,
                                                                   [this] { return m_cancelled.load(); });
        return made ? QImage(output) : QImage();
    }

    QString m_kind;
    int m_page;
    std::string m_path;
    QSize m_size;
    QImage m_image;
    std::atomic<bool> m_cancelled {false};
};

} // namespace

PreviewImageProvider::PreviewImageProvider()
{
    m_pool.setMaxThreadCount(kMaxThreads);
}

QQuickImageResponse* PreviewImageProvider::requestImageResponse(const QString& id, const QSize& requestedSize)
{
    auto* response = new PreviewResponse(id, requestedSize);
    m_pool.start(response);
    return response;
}
