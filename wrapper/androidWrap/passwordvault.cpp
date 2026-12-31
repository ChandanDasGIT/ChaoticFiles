#include "passwordvault.h"

#include <QCoreApplication>
#include <QJniObject>

namespace {

constexpr char kVault[] = "io/github/chandandasgit/chaoticfiles/PasswordVault";

QJniObject context() { return QJniObject(QNativeInterface::QAndroidApplication::context()); }
QJniObject text(const std::string& string) { return QJniObject::fromString(QString::fromStdString(string)); }

} // namespace

Passwords::Store passwordVault()
{
    return {
        [](const std::string& address, const std::string& password) -> bool {
            return QJniObject::callStaticMethod<jboolean>(kVault, "save", "(Landroid/content/Context;Ljava/lang/String;Ljava/lang/String;)Z",
                                                          context().object(), text(address).object<jstring>(), text(password).object<jstring>());
        },
        [](const std::string& address) {
            return QJniObject::callStaticObjectMethod(kVault, "load", "(Landroid/content/Context;Ljava/lang/String;)Ljava/lang/String;",
                                                      context().object(), text(address).object<jstring>()).toString().toStdString();
        },
        [](const std::string& address) {
            QJniObject::callStaticMethod<void>(kVault, "clear", "(Landroid/content/Context;Ljava/lang/String;)V",
                                               context().object(), text(address).object<jstring>());
        },
    };
}
