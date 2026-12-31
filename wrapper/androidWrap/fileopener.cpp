#include "fileopener.h"

#include "webdav/webdav.h"

#include <QCoreApplication>
#include <QJniObject>

void FileOpener::open(const QString& path)
{
    start(path, false);
}

void FileOpener::openWith(const QString& path)
{
    start(path, true);
}

void FileOpener::start(const QString& path, bool choose)
{
    m_job.cancel();
    setProgress(-1);
    m_job.start([this, path, choose](const BackgroundJob::Handle& handle) {
        std::string file;
        const Outcome outcome = WebDav::localCopy(path.toStdString(), file, [this, &handle](double done) {
            handle.post([this, done] { QMetaObject::invokeMethod(this, [this, done] { setProgress(done); }, Qt::QueuedConnection); });
        }, [&handle] { return handle.cancelled(); });
        handle.post([this, outcome, file, choose] {
            QMetaObject::invokeMethod(this, [this, outcome, file, choose] {
                setProgress(-1);
                if (outcome.ok) hand(QString::fromStdString(file), choose);
                else emit failed(QStringLiteral("The file was not opened"), QString::fromStdString(outcome.error));
            }, Qt::QueuedConnection);
        });
    });
}

void FileOpener::setProgress(double progress)
{
    if (progress == m_progress) return;
    m_progress = progress;
    emit progressChanged();
}

void FileOpener::hand(const QString& path, bool choose)
{
    const QJniObject context(QNativeInterface::QAndroidApplication::context());
    const QJniObject name = QJniObject::fromString(path);
    const bool opened = QJniObject::callStaticMethod<jboolean>("io/github/chandandasgit/chaoticfiles/FileOpener", "open",
        "(Landroid/content/Context;Ljava/lang/String;Z)Z", context.object(), name.object<jstring>(), jboolean(choose));
    if (!opened) emit failed(QStringLiteral("The file was not opened"), QStringLiteral("No app on this phone opens this kind of file."));
}
