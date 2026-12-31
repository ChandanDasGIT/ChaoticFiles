#pragma once
#include "tasks/backgroundjob.h"

#include <QHash>
#include <QObject>
#include <QSettings>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

// The sidebar's lists (PlacesController in QML). Drives and network folders are checked every few seconds on a
// background thread, so one that is plugged in or removed shows up by itself.
class PlacesController : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(QVariantList places READ places CONSTANT)
    Q_PROPERTY(QString exampleAddress READ exampleAddress CONSTANT)
    Q_PROPERTY(QVariantList bookmarks READ bookmarks NOTIFY bookmarksChanged)
    Q_PROPERTY(QVariantList drives READ drives NOTIFY drivesChanged)      // [{name, path, kind, device, mounted}]; a phone's device is its mtp:// address
    Q_PROPERTY(QVariantList shares READ shares NOTIFY drivesChanged)      // [{name, path, kind, uri, address, mounted, remembered}]

public:
    explicit PlacesController(QObject* parent = nullptr);

    QVariantList places() const { return m_places; }
    QString exampleAddress() const;
    QVariantList drives() const { return m_drives; }
    QVariantList shares() const { return m_shares; }
    QVariantList bookmarks() const;

    Q_INVOKABLE void mount(const QString& device);
    Q_INVOKABLE void unmount(const QString& device);
    Q_INVOKABLE void connectShare(const QString& address, const QString& user, const QString& password, bool remember);
    Q_INVOKABLE void connectSavedShare(const QString& address);
    Q_INVOKABLE void forgetShare(const QString& address);
    Q_INVOKABLE void disconnectShare(const QString& uri);

    Q_INVOKABLE void addBookmark(const QString& path);
    Q_INVOKABLE void removeBookmark(const QString& path);
    Q_INVOKABLE bool isBookmarked(const QString& path) const;
    Q_INVOKABLE void pinUrls(const QList<QUrl>& urls, int index = -1);   // folders dropped on the sidebar; -1 is the end
    Q_INVOKABLE void moveBookmark(const QString& path, int index);       // index: where it goes in the list as it is now
    Q_INVOKABLE bool hasFolder(const QStringList& paths) const;
    Q_INVOKABLE void refreshBookmarks();                                 // one of them got a new icon

signals:
    void drivesChanged();
    void bookmarksChanged();
    void mounted(const QString& path);                // a drive or share is ready: go there
    void connectFinished(const QString& failure);     // empty when it worked
    void problem(const QString& title, const QString& text);
    void message(const QString& text);

private:
    void updateDrives();
    void readPinIcons();
    void connectSavedShares();
    void placeBookmarks(const QStringList& paths, int index);

    QVariantList m_places;
    QVariantList m_drives;
    QVariantList m_shares;
    BackgroundJob m_scan;
    bool m_scanning = false;                          // one at a time: checks that hang must not pile up
    bool m_scanAgain = false;
    QHash<QString, QString> m_pinIcons;               // of pinned folders on servers and phones
    BackgroundJob m_iconJob;
    bool m_readingIcons = false;
    bool m_readIconsAgain = false;
    BackgroundJob m_action;
    BackgroundJob m_reconnect;
    QSettings m_settings;
    QTimer m_timer;
};
