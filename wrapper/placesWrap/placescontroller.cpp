#include "placescontroller.h"

#include "drives/drives.h"
#include "foldericons/foldericons.h"
#include "network/networkshares.h"
#include "network/savedservers.h"
#include "pathbar/pathbar.h"
#include "phones/phones.h"
#include "places/places.h"
#include "trash/trash.h"

#include <algorithm>
#include <sys/stat.h>
#include <utility>

namespace {

constexpr int kDriveCheckMs = 4000;

bool isFolder(const QString& path)
{
    struct stat info {};
    return !path.isEmpty() && stat(path.toStdString().c_str(), &info) == 0 && S_ISDIR(info.st_mode);
}

QVariantList drivesList(const std::vector<Place>& mountedDrives, const std::vector<DriveDevice>& others,
                        const std::vector<Phone>& phones)
{
    QVariantList list;
    for (const Place& place : mountedDrives) {
        list.append(QVariantMap {
            {"name", QString::fromStdString(place.name)},
            {"path", QString::fromStdString(place.path)},
            {"kind", QStringLiteral("drive")},
            {"device", QString::fromStdString(place.device)},
            {"mounted", true},
        });
    }
    for (const DriveDevice& drive : others) {
        list.append(QVariantMap {
            {"name", QString::fromStdString(drive.displayName())},
            {"path", QString()},
            {"kind", QStringLiteral("drive")},
            {"device", QString::fromStdString(drive.device)},
            {"mounted", false},
        });
    }
    for (const Phone& phone : phones) {
        list.append(QVariantMap {
            {"name", QString::fromStdString(phone.name)},
            {"path", QString::fromStdString(phone.path)},
            {"kind", QStringLiteral("phone")},
            {"device", QString::fromStdString(phone.uri)},
            {"mounted", !phone.path.empty()},
        });
    }
    return list;
}

QVariantList sharesList(const std::vector<ServerEntry>& servers)
{
    QVariantList list;
    for (const ServerEntry& server : servers) {
        list.append(QVariantMap {
            {"name", QString::fromStdString(server.name)},
            {"path", QString::fromStdString(server.path)},
            {"kind", QStringLiteral("network")},
            {"uri", QString::fromStdString(server.uri)},
            {"address", QString::fromStdString(server.address)},
            {"mounted", !server.path.empty()},
            {"remembered", !server.address.empty()},
        });
    }
    return list;
}

QVariantList toList(const std::vector<Place>& places)
{
    QVariantList list;
    list.reserve(static_cast<qsizetype>(places.size()));
    for (const Place& place : places) {
        list.append(QVariantMap {
            {"name", QString::fromStdString(place.name)},
            {"path", QString::fromStdString(place.path)},
            {"kind", QString::fromStdString(place.kind)},
        });
    }
    return list;
}

} // namespace

PlacesController::PlacesController(QObject* parent)
    : QObject(parent), m_places(toList(Places::userPlaces())), m_drives(drivesList(Places::drives(), {}, {}))
{
    Trash::ensureExists();
    connect(&m_timer, &QTimer::timeout, this, &PlacesController::updateDrives);
    m_timer.start(kDriveCheckMs);
    updateDrives();
    connectSavedShares();
    connect(this, &PlacesController::bookmarksChanged, this, &PlacesController::readPinIcons);
    readPinIcons();
}

QString PlacesController::exampleAddress() const { return QString::fromStdString(NetworkShares::exampleAddress()); }

QVariantList PlacesController::bookmarks() const
{
    QVariantList list;
    for (const QString& path : m_settings.value("places/bookmarks").toStringList()) {
        const std::string folder = path.toStdString();
        const std::string icon = NetworkShares::isOnServer(folder) ? m_pinIcons.value(path).toStdString() : FolderIcons::read(folder);
        list.append(QVariantMap {
            {"name", QString::fromStdString(PathBar::tabTitle(path.toStdString()))},
            {"path", path},
            {"kind", QStringLiteral("bookmark")},
            {"iconKey", QString::fromStdString(FolderIcons::iconOf(icon))},
            {"colorKey", QString::fromStdString(FolderIcons::colorOf(icon))},
        });
    }
    return list;
}

void PlacesController::addBookmark(const QString& path)
{
    QStringList paths = m_settings.value("places/bookmarks").toStringList();
    if (paths.contains(path)) return;
    paths << path;
    m_settings.setValue("places/bookmarks", paths);
    emit bookmarksChanged();
}

void PlacesController::removeBookmark(const QString& path)
{
    QStringList paths = m_settings.value("places/bookmarks").toStringList();
    if (paths.removeAll(path) == 0) return;
    m_settings.setValue("places/bookmarks", paths);
    emit bookmarksChanged();
}

bool PlacesController::isBookmarked(const QString& path) const
{
    return m_settings.value("places/bookmarks").toStringList().contains(path);
}

void PlacesController::pinUrls(const QList<QUrl>& urls, int index)
{
    m_pinJob.start([this, urls, index](const BackgroundJob::Handle& handle) {        // a server or phone may not answer
        QStringList folders;
        for (const QUrl& url : urls) {
            const QString path = url.adjusted(QUrl::StripTrailingSlash).toLocalFile();
            if (isFolder(path)) folders << path;
        }
        handle.post([this, folders, index] {
            QMetaObject::invokeMethod(this, [this, folders, index] {
                if (folders.isEmpty()) emit message(QStringLiteral("Only folders can be pinned."));
                else placeBookmarks(folders, index);
            }, Qt::QueuedConnection);
        });
    });
}

void PlacesController::moveBookmark(const QString& path, int index)
{
    if (isBookmarked(path)) placeBookmarks({path}, index);
}

void PlacesController::placeBookmarks(const QStringList& paths, int index)
{
    const QStringList saved = m_settings.value("places/bookmarks").toStringList();
    std::vector<std::string> pins, moved;
    for (const QString& path : saved) pins.push_back(path.toStdString());
    for (const QString& path : paths) moved.push_back(path.toStdString());

    QStringList placed;
    const std::size_t at = index < 0 ? pins.size() : static_cast<std::size_t>(index);
    for (const std::string& path : Places::placePins(pins, moved, at)) placed << QString::fromStdString(path);
    if (placed == saved) return;
    m_settings.setValue("places/bookmarks", placed);
    emit bookmarksChanged();
}

void PlacesController::refreshBookmarks()
{
    emit bookmarksChanged();
}

// A pinned folder on a server or phone may not answer, and the window must not wait for it.
void PlacesController::readPinIcons()
{
    std::vector<std::string> paths;
    for (const QString& path : m_settings.value("places/bookmarks").toStringList())
        if (NetworkShares::isOnServer(path.toStdString())) paths.push_back(path.toStdString());
    if (paths.empty()) return;
    if (m_readingIcons) { m_readIconsAgain = true; return; }
    m_readingIcons = true;
    m_iconJob.start([this, paths](const BackgroundJob::Handle& handle) {
        QHash<QString, QString> icons;
        for (const std::string& path : paths) icons.insert(QString::fromStdString(path), QString::fromStdString(FolderIcons::read(path)));
        handle.post([this, icons] {
            QMetaObject::invokeMethod(this, [this, icons] {
                m_readingIcons = false;
                const bool again = std::exchange(m_readIconsAgain, false);
                if (icons != m_pinIcons) {
                    m_pinIcons = icons;
                    emit bookmarksChanged();
                } else if (again) {
                    readPinIcons();
                }
            }, Qt::QueuedConnection);
        });
    });
}

void PlacesController::updateDrives()
{
    if (m_scanning) { m_scanAgain = true; return; }
    m_scanning = true;
    m_scan.start([this](const BackgroundJob::Handle& handle) {
        const std::string gio = NetworkShares::gioList([&handle] { return handle.cancelled(); });
        QVariantList drives = drivesList(Places::drives(), Drives::unmounted(), Phones::list(gio));
        QVariantList shares = sharesList(SavedServers::entries(NetworkShares::list(gio), SavedServers::list()));
        handle.post([this, drives, shares] {
            QMetaObject::invokeMethod(this, [this, drives, shares] {
                m_scanning = false;
                if (std::exchange(m_scanAgain, false)) updateDrives();
                if (drives == m_drives && shares == m_shares) return;
                m_drives = drives;
                m_shares = shares;
                emit drivesChanged();
            }, Qt::QueuedConnection);
        });
    });
}

void PlacesController::mount(const QString& device)
{
    m_action.start([this, device](const BackgroundJob::Handle& handle) {
        std::string mountPoint;
        const std::string name = device.toStdString();
        const Outcome outcome = Phones::isPhoneUri(name) ? Phones::mount(name, &mountPoint) : Drives::mount(name, &mountPoint);
        handle.post([this, outcome, mountPoint] {
            QMetaObject::invokeMethod(this, [this, outcome, mountPoint] {
                updateDrives();
                if (outcome.ok) emit mounted(QString::fromStdString(mountPoint));
                else emit problem(QStringLiteral("The drive was not mounted"), QString::fromStdString(outcome.error));
            }, Qt::QueuedConnection);
        });
    });
}

void PlacesController::unmount(const QString& device)
{
    m_action.start([this, device](const BackgroundJob::Handle& handle) {
        const std::string name = device.toStdString();
        const Outcome outcome = Phones::isPhoneUri(name) ? Phones::unmount(name) : Drives::unmount(name);
        handle.post([this, outcome] {
            QMetaObject::invokeMethod(this, [this, outcome] {
                updateDrives();
                if (!outcome.ok) emit problem(QStringLiteral("The drive was not unmounted"), QString::fromStdString(outcome.error));
            }, Qt::QueuedConnection);
        });
    });
}

void PlacesController::connectSavedShares()
{
    m_reconnect.start([this](const BackgroundJob::Handle& handle) {
        const std::string failure = SavedServers::connectAll([handle] { return handle.cancelled(); });
        handle.post([this, failure] {
            QMetaObject::invokeMethod(this, [this, failure] {
                updateDrives();
                if (!failure.empty()) emit message(QString::fromStdString(failure));
            }, Qt::QueuedConnection);
        });
    });
}

void PlacesController::connectShare(const QString& address, const QString& user, const QString& password, bool remember)
{
    m_action.start([this, address, user, password, remember](const BackgroundJob::Handle& handle) {
        const ServerConnection connection = SavedServers::connect(address.toStdString(), user.toStdString(), password.toStdString(),
                                                                  remember, [&handle] { return handle.cancelled(); });
        handle.post([this, connection] {
            QMetaObject::invokeMethod(this, [this, connection] {
                updateDrives();
                emit connectFinished(QString::fromStdString(connection.outcome.error));
                if (!connection.path.empty()) emit mounted(QString::fromStdString(connection.path));
                if (!connection.notSaved.empty())
                    emit problem(QStringLiteral("The server was not remembered"), QString::fromStdString(connection.notSaved));
            }, Qt::QueuedConnection);
        });
    });
}

void PlacesController::connectSavedShare(const QString& address)
{
    m_action.start([this, address](const BackgroundJob::Handle& handle) {
        const ServerConnection connection = SavedServers::connectSaved(address.toStdString(), [&handle] { return handle.cancelled(); });
        handle.post([this, connection] {
            QMetaObject::invokeMethod(this, [this, connection] {
                updateDrives();
                if (!connection.path.empty()) emit mounted(QString::fromStdString(connection.path));
                if (!connection.outcome.ok)
                    emit problem(QStringLiteral("The server was not connected"), QString::fromStdString(connection.outcome.error));
            }, Qt::QueuedConnection);
        });
    });
}

void PlacesController::forgetShare(const QString& address)
{
    m_action.start([this, address](const BackgroundJob::Handle& handle) {
        const Outcome outcome = SavedServers::forget(address.toStdString());
        handle.post([this, outcome] {
            QMetaObject::invokeMethod(this, [this, outcome] {
                updateDrives();
                if (!outcome.ok) emit problem(QStringLiteral("Forget Server"), QString::fromStdString(outcome.error));
            }, Qt::QueuedConnection);
        });
    });
}

void PlacesController::disconnectShare(const QString& uri)
{
    m_action.start([this, uri](const BackgroundJob::Handle& handle) {
        const Outcome outcome = NetworkShares::disconnect(uri.toStdString());
        handle.post([this, outcome] {
            QMetaObject::invokeMethod(this, [this, outcome] {
                updateDrives();
                if (!outcome.ok) emit problem(QStringLiteral("The connection was not closed"), QString::fromStdString(outcome.error));
            }, Qt::QueuedConnection);
        });
    });
}
