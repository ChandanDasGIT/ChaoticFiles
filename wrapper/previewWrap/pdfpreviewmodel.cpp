#include "pdfpreviewmodel.h"

#include "preview/pdfpages.h"

PdfPreviewModel::PdfPreviewModel(QObject* parent)
    : QObject(parent)
{
}

void PdfPreviewModel::show(const QVariantList& pages, const QString& problem)
{
    m_pages = pages;
    m_problem = problem;
    emit pagesChanged();
}

void PdfPreviewModel::setPath(const QString& path)
{
    if (path == m_path) return;
    m_job.cancel();
    m_path = path;
    emit pathChanged();
    show({}, {});
    if (path.isEmpty()) return;

    m_job.start([this, path](const BackgroundJob::Handle& handle) {
        const PdfFile file = PdfPages::read(path.toStdString(), [&handle] { return handle.cancelled(); });
        QVariantList pages;
        pages.reserve(static_cast<qsizetype>(file.pages.size()));
        for (const PdfPage& page : file.pages) pages.append(QVariantMap {{"width", page.width}, {"height", page.height}});
        handle.post([this, path, pages, problem = QString::fromStdString(file.problem)] {
            QMetaObject::invokeMethod(this, [this, path, pages, problem] {
                if (path == m_path) show(pages, problem);
            }, Qt::QueuedConnection);
        });
    });
}
