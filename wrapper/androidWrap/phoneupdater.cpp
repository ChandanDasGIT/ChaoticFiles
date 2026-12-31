#include "phoneupdater.h"

#include "wrapper/updateWrap/updatecontroller.h"

#include <QCoreApplication>
#include <QGuiApplication>
#include <QJniObject>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>

namespace {

constexpr char kInstaller[] = "io/github/chandandasgit/chaoticfiles/AppInstaller";
constexpr char kPending[] = "updates/pending";

QJniObject context()
{
    return QJniObject(QNativeInterface::QAndroidApplication::context());
}

bool ask(const char* question)
{
    return QJniObject::callStaticMethod<jboolean>(kInstaller, question, "(Landroid/content/Context;)Z", context().object());
}

std::string apkFolder()
{
    return QJniObject::callStaticObjectMethod(kInstaller, "apkFolder", "(Landroid/content/Context;)Ljava/lang/String;",
                                              context().object()).toString().toStdString();
}

PhoneUpdate::Release releaseFrom(const QJsonObject& json)
{
    PhoneUpdate::Release release;
    release.version = UpdateController::versionOf(json).toStdString();
    release.notes = json.value("body").toString().trimmed().toStdString();
    for (const QJsonValue& asset : json.value("assets").toArray()) {
        const std::string name = asset["name"].toString().toStdString();
        if (!PhoneUpdate::isPhoneFile(name)) continue;
        release.fileName = name;
        release.url = asset["browser_download_url"].toString().toStdString();
        release.size = asset["size"].toInteger();
        release.digest = asset["digest"].toString().toStdString();
    }
    return release;
}

} // namespace

PhoneUpdater::PhoneUpdater(QObject* parent)
    : QObject(parent)
    , m_update(QCoreApplication::applicationVersion().toStdString())
{
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
        if (m_update.screenChanged(state == Qt::ApplicationActive)) {
            remember(kPending, {});
            emit changed();
            emit windowWanted();
        }
        goOn();
    });
}

void PhoneUpdater::remember(const char* key, const QString& version)
{
    m_settings.setValue(key, version);
    m_settings.sync();
}

void PhoneUpdater::start()
{
    PhoneUpdate::removeOldFiles(apkFolder(), QCoreApplication::applicationVersion().toStdString());
    const bool show = m_update.start(m_settings.value(kPending).toString().toStdString());
    remember(kPending, {});
    if (show) {
        emit changed();
        emit windowWanted();
    }
    if (m_update.checksAtStart(UpdateController::instance()->autoCheck())) look(false);
}

void PhoneUpdater::checkNow()
{
    look(true);
}

void PhoneUpdater::look(bool byHand)
{
    if (!m_update.startCheck(byHand)) return;
    emit changed();
    QNetworkReply* reply = UpdateController::instance()->askLatest();
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        const QJsonObject json = QJsonDocument::fromJson(reply->readAll()).object();
        const QString version = UpdateController::versionOf(json);
        if (reply->error() != QNetworkReply::NoError || version.isEmpty()) {
            m_update.checkFailed();
            emit changed();
            return;
        }
        UpdateController::instance()->rememberLatest(version);
        const bool show = m_update.found(releaseFrom(json), UpdateController::instance()->skippedVersion().toStdString());
        emit changed();
        if (show) emit windowWanted();
    });
}

void PhoneUpdater::mainAction()
{
    switch (m_update.mainStep()) {
    case PhoneUpdate::Step::OpenPermission:
        if (!ask("openInstallSettings")) m_update.failed(PhoneUpdate::Problem::Settings);
        emit changed();
        break;
    case PhoneUpdate::Step::Download: download(); break;
    case PhoneUpdate::Step::OpenPage: openPage(); break;
    case PhoneUpdate::Step::Nothing: break;
    }
}

void PhoneUpdater::openPage()
{
    UpdateController::instance()->openReleasePage();
    emit windowDone();
}

void PhoneUpdater::skip()
{
    UpdateController::instance()->skipVersion(QString::fromStdString(m_update.release().version));
    emit windowDone();
}

void PhoneUpdater::download()
{
    const bool started = m_update.startDownload(apkFolder());
    emit changed();
    if (!started) return;
    if (m_update.needsDownload()) fetch();
    else finish();
}

void PhoneUpdater::fetch()
{
    m_part.setFileName(QString::fromStdString(m_update.part()));
    if (!m_part.open(QIODevice::Append)) {
        m_update.failed(PhoneUpdate::Problem::Saving);
        emit changed();
        return;
    }
    const std::int64_t from = m_update.resumeFrom();
    QNetworkReply* reply = UpdateController::instance()->get(QString::fromStdString(m_update.release().url), from);
    m_reply = reply;
    const auto status = [reply] { return reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(); };
    const auto save = [this, reply, status, from] {
        const QByteArray bytes = reply->readAll();
        if (PhoneUpdate::bodyOf(status(), from) == PhoneUpdate::Body::Ignore) return;
        if (m_part.write(bytes) != bytes.size()) { reply->abort(); return; }
        if (m_update.progress(m_part.pos())) emit changed();
    };
    connect(reply, &QNetworkReply::metaDataChanged, this, [this, from, status] {
        if (PhoneUpdate::bodyOf(status(), from) != PhoneUpdate::Body::StartOver) return;
        m_part.resize(0);
        m_part.seek(0);
    });
    connect(reply, &QNetworkReply::readyRead, this, save);
    connect(reply, &QNetworkReply::finished, this, [this, reply, status, save] {
        reply->deleteLater();
        const bool complete = reply->error() == QNetworkReply::NoError;
        if (complete) save();
        const bool saved = m_part.flush();
        m_part.close();
        if (PhoneUpdate::partIsUseless(status())) m_part.remove();
        if (complete && saved) { finish(); return; }
        m_update.failed(PhoneUpdate::Problem::Download);
        emit changed();
    });
}

void PhoneUpdater::finish()
{
    const std::string target = m_update.target();
    const PhoneUpdate::Release release = m_update.release();
    m_job.start([this, target, release](const BackgroundJob::Handle& handle) {
        const std::string error = PhoneUpdate::finish(target, release.size, release.digest, [&handle] { return handle.cancelled(); });
        handle.post([this, error] {
            QMetaObject::invokeMethod(this, [this, error] {
                m_update.downloaded(error);
                emit changed();
                goOn();
            }, Qt::QueuedConnection);
        });
    });
}

void PhoneUpdater::goOn()
{
    const PhoneUpdate::Next next = m_update.next(QGuiApplication::applicationState() == Qt::ApplicationActive, ask("canInstall"));
    emit changed();
    if (next != PhoneUpdate::Next::Install) return;
    const QJniObject file = QJniObject::fromString(QString::fromStdString(m_update.file()));
    remember(kPending, QString::fromStdString(m_update.release().version));
    m_update.handedOver();
    if (QJniObject::callStaticMethod<jboolean>(kInstaller, "install", "(Landroid/content/Context;Ljava/lang/String;)Z",
                                               context().object(), file.object<jstring>())) {
        emit windowDone();
        return;
    }
    remember(kPending, {});
    m_update.failed(PhoneUpdate::Problem::Installer);
    emit changed();
}

void PhoneUpdater::cancel()
{
    m_job.cancel();
    if (m_reply) {
        m_reply->disconnect(this);
        m_reply->abort();
        m_reply->deleteLater();
        m_part.close();
    }
    m_update.cancel();
    emit changed();
}
