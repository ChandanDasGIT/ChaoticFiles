#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>

// Android only (StorageAccess in QML): the "All files access" a file manager needs, which is given in Android's settings.
class StorageAccess : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(bool granted READ granted NOTIFY grantedChanged)

public:
    explicit StorageAccess(QObject* parent = nullptr);

    bool granted() const { return m_granted; }
    Q_INVOKABLE void request();            // opens Android's settings page for it

    // Points Home at the phone's storage, and the files of this app at its private folder. Call it first in main().
    static void prepareEnvironment();

signals:
    void grantedChanged();

private:
    void check();

    bool m_granted = false;
};
