#include "uploader.h"

#include "format/format.h"
#include "operationscontroller.h"
#include "settingscontroller.h"
#include "webdav/webdav.h"

#include <QCoreApplication>
#include <QGuiApplication>
#include <QJniArray>
#include <QJniEnvironment>
#include <QJniObject>

namespace {

constexpr auto kShare = "io/github/chandandasgit/chaoticfiles/ShareActivity";
constexpr auto kService = "io/github/chandandasgit/chaoticfiles/UploadService";

QJniObject context() { return QJniObject(QNativeInterface::QAndroidApplication::context()); }

std::vector<std::string> toStd(const QStringList& list)
{
    std::vector<std::string> all;
    for (const QString& item : list) all.push_back(item.toStdString());
    return all;
}

std::string ask(const char* method, const QString& address)
{
    return QJniObject::callStaticObjectMethod(kShare, method, "(Landroid/content/Context;Ljava/lang/String;)Ljava/lang/String;",
                                              context().object(), QJniObject::fromString(address).object<jstring>()).toString().toStdString();
}

SharedFile::Copy copier(const QString& address)
{
    return [address](const std::string& target, const std::function<bool(std::uint64_t)>& wrote) {
        const QJniObject copy("io/github/chandandasgit/chaoticfiles/ShareActivity$Copy", "(Landroid/content/Context;Ljava/lang/String;Ljava/lang/String;)V",
                              context().object(), QJniObject::fromString(address).object<jstring>(),
                              QJniObject::fromString(QString::fromStdString(target)).object<jstring>());
        int count = 0;
        do count = copy.callMethod<jint>("more", "()I");
        while (count > 0 && wrote(static_cast<std::uint64_t>(count)));
        return copy.callMethod<jboolean>("close", "()Z") && count == 0;
    };
}

} // namespace

Uploader::Uploader(QObject* parent)
    : QObject(parent)
{
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
        if (state == Qt::ApplicationActive) takeShared();
    });
    QMetaObject::invokeMethod(this, &Uploader::takeShared, Qt::QueuedConnection);
    connect(OperationsController::instance(), &OperationsController::uploadsChanged, this, &Uploader::showUploads);
}

void Uploader::takeShared()
{
    const QJniObject all = QJniObject::callStaticObjectMethod(kShare, "take", "()[Ljava/lang/String;");
    QJniEnvironment env;
    const auto array = all.object<jobjectArray>();
    QStringList addresses;
    for (jsize i = 0; array && i < env->GetArrayLength(array); ++i)
        addresses << QJniObject::fromLocalRef(env->GetObjectArrayElement(array, i)).toString();
    if (addresses.isEmpty()) return;
    m_shared = addresses;
    show(m_choice.choosePlace({}, static_cast<std::size_t>(addresses.size())));
}

bool Uploader::canUpload(const QStringList& paths) const
{
    return WebDav::canUpload(toStd(paths));
}

void Uploader::chooseFiles(const QString& destination)
{
    m_shared.clear();
    show(m_choice.chooseFiles(destination.toStdString()));
}

void Uploader::choosePlace(const QStringList& paths)
{
    m_shared.clear();
    show(m_choice.choosePlace(toStd(paths), 0));
}

bool Uploader::takeServer(const QString& path)
{
    if (!m_choice.takeServer()) return false;
    show(path.toStdString());
    return true;
}

void Uploader::show(const std::string& folder)
{
    FolderSession* before = folder.empty() ? nullptr : m_session;
    if (!folder.empty()) {
        m_session = new FolderSession(std::make_shared<Tab>(folder), SettingsController::instance()->showHidden(), this);
        connect(m_session, &FolderSession::stateChanged, this, &Uploader::readyChanged);
        connect(m_session, &FolderSession::selectionChanged, this, &Uploader::readyChanged);
        m_session->setActive(true);
        emit sessionChanged();
    }
    emit openChanged();
    emit changed();
    emit readyChanged();
    if (!before) return;
    before->stop();
    before->deleteLater();
}

void Uploader::tap(int row)
{
    switch (m_choice.tap(m_session->isFolder(row))) {
    case UploadChoice::Tap::OpenFolder: m_session->openRow(row); break;
    case UploadChoice::Tap::Tick: tick(row); break;
    case UploadChoice::Tap::Nothing: break;
    }
}

void Uploader::tick(int row)
{
    m_session->click(row, Qt::ControlModifier);
}

void Uploader::back()
{
    if (m_choice.backLeaves(m_session && m_session->canGoBack())) close();
    else m_session->goBack();
}

void Uploader::close()
{
    m_choice.close();
    m_shared.clear();
    if (m_session) m_session->stop();
    emit openChanged();
    emit changed();
    emit readyChanged();
}

bool Uploader::ready() const
{
    return m_session && m_choice.ready(m_session->loading(), !m_session->error().isEmpty(), m_session->selectedCount());
}

QString Uploader::summary() const
{
    return QString::fromStdString(m_choice.summary(m_session ? m_session->selectionText().toStdString() : std::string()));
}

void Uploader::start()
{
    if (!ready()) return;
    const std::string destination = m_choice.destination(m_session->path().toStdString());
    const std::vector<std::string> paths = m_choice.sources(toStd(m_session->selectedItems()));
    std::vector<SharedFile> shared;
    for (const QString& address : std::as_const(m_shared)) shared.push_back({ask("name", address), ask("path", address), copier(address)});
    close();
    OperationsController::instance()->upload(paths, std::move(shared), destination);
}

void Uploader::showUploads()
{
    const OperationsController* operations = OperationsController::instance();
    const QString title = operations->uploadTitle();
    if (!title.isEmpty()) {
        m_notified = true;
        QJniObject::callStaticMethod<void>(kService, "show", "(Landroid/content/Context;Ljava/lang/String;Ljava/lang/String;I)V",
                                           context().object(), QJniObject::fromString(title).object<jstring>(),
                                           QJniObject::fromString(operations->uploadDetail()).object<jstring>(), jint(operations->uploadProgress() * 100));
    } else if (m_notified) {
        m_notified = false;
        QJniObject::callStaticMethod<void>(kService, "hide", "()V");
    }
}
