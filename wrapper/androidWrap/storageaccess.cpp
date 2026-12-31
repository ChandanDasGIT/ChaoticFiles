#include "storageaccess.h"

#include <QCoreApplication>
#include <QGuiApplication>
#include <QJniEnvironment>
#include <QJniObject>

namespace {

QJniObject context()
{
    return QJniObject(QNativeInterface::QAndroidApplication::context());
}

QByteArray pathOf(const QJniObject& file)
{
    return file.callObjectMethod<jstring>("getAbsolutePath").toString().toUtf8();
}

} // namespace

StorageAccess::StorageAccess(QObject* parent)
    : QObject(parent)
{
    check();
    // it is given in another app, so look again on the way back
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
        if (state == Qt::ApplicationActive) check();
    });
}

void StorageAccess::check()
{
    const bool granted = QJniObject::callStaticMethod<jboolean>("android/os/Environment", "isExternalStorageManager");
    if (granted == m_granted) return;
    m_granted = granted;
    emit grantedChanged();
}

void StorageAccess::request()
{
    const QJniObject name = context().callObjectMethod<jstring>("getPackageName");
    const QJniObject uri = QJniObject::callStaticObjectMethod("android/net/Uri", "parse", "(Ljava/lang/String;)Landroid/net/Uri;",
                                                              QJniObject::fromString("package:" + name.toString()).object<jstring>());
    const QJniObject action = QJniObject::fromString(QStringLiteral("android.settings.MANAGE_APP_ALL_FILES_ACCESS_PERMISSION"));
    const QJniObject intent("android/content/Intent", "(Ljava/lang/String;Landroid/net/Uri;)V", action.object<jstring>(), uri.object());
    context().callMethod<void>("startActivity", "(Landroid/content/Intent;)V", intent.object());
}

void StorageAccess::prepareEnvironment()
{
    qputenv("HOME", pathOf(QJniObject::callStaticObjectMethod("android/os/Environment", "getExternalStorageDirectory", "()Ljava/io/File;")));
    const QByteArray own = pathOf(context().callObjectMethod("getFilesDir", "()Ljava/io/File;"));
    qputenv("XDG_CONFIG_HOME", own + "/config");
    qputenv("XDG_DATA_HOME", own + "/data");
    qputenv("XDG_CACHE_HOME", pathOf(context().callObjectMethod("getCacheDir", "()Ljava/io/File;")));
}
