#pragma once
#include <QQuickAsyncImageProvider>
#include <QThreadPool>

// Pictures for quick look, made off the UI thread and not kept: image://preview/pdf/<page>/<encoded path> is a page of
// a PDF, image://preview/cover/0/<encoded path> the cover of a song at its full size.
class PreviewImageProvider : public QQuickAsyncImageProvider {
public:
    PreviewImageProvider();

    QQuickImageResponse* requestImageResponse(const QString& id, const QSize& requestedSize) override;

private:
    QThreadPool m_pool;
};
