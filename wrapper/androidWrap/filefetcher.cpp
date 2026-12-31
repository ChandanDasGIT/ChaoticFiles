#include "filefetcher.h"

#include "webdav/webdav.h"

void FileFetcher::setPath(const QString& path)
{
    if (path == m_path) return;
    m_path = path;
    emit pathChanged();
    look();
}

void FileFetcher::setAhead(bool ahead)
{
    if (ahead == m_ahead) return;
    m_ahead = ahead;
    emit aheadChanged();
    if (m_file.isEmpty()) look();
}

void FileFetcher::look()
{
    m_job.cancel();
    std::string file;
    const bool ready = m_path.isEmpty() || WebDav::isAtHand(m_path.toStdString(), file);
    m_file = ready ? QString::fromStdString(file) : QString();
    m_problem.clear();
    m_progress = ready ? -1 : 0;
    emit progressChanged();
    emit fileChanged();
    if (!ready && !m_ahead) download();
}

void FileFetcher::download()
{
    const QString path = m_path;
    m_job.start([this, path](const BackgroundJob::Handle& handle) {
        const auto toUi = [this, &handle, path](std::function<void()> work) {
            handle.post([this, path, work = std::move(work)] {
                QMetaObject::invokeMethod(this, [this, path, work] { if (path == m_path) work(); }, Qt::QueuedConnection);
            });
        };
        std::string file;
        const Outcome outcome = WebDav::localCopy(path.toStdString(), file, [&](double done) {
            toUi([this, done] { m_progress = done; emit progressChanged(); });
        }, [&handle] { return handle.cancelled(); });
        toUi([this, outcome, file] {
            if (outcome.ok) m_file = QString::fromStdString(file);
            m_problem = QString::fromStdString(outcome.error);
            emit fileChanged();
        });
    });
}
