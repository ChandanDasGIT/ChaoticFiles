#include "tabscontroller.h"

#include "foldersession.h"
#include "pathbar/pathbar.h"
#include "phones/phones.h"
#include "settingscontroller.h"

#include <QCoreApplication>
#include <algorithm>
#include <QJSEngine>

TabsController* TabsController::instance()
{
    static TabsController* controller = new TabsController(QCoreApplication::instance());
    return controller;
}

TabsController* TabsController::create(QQmlEngine*, QJSEngine*)
{
    TabsController* controller = instance();
    QJSEngine::setObjectOwnership(controller, QJSEngine::CppOwnership);
    return controller;
}

TabsController::TabsController(QObject* parent)
    : QAbstractListModel(parent)
{
    SettingsController* settings = SettingsController::instance();
    connect(settings, &SettingsController::showHiddenChanged, this, [this, settings] {
        for (FolderSession* session : m_sessions) session->setShowHidden(settings->showHidden());
    });
    connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, this, [this, settings] {
        settings->rememberTabs(folders(), m_tabs.current());
    });
}

void TabsController::start(const QStringList& folders, int current)
{
    SettingsController* settings = SettingsController::instance();
    if (folders.isEmpty()) current = settings->startTab();
    for (const QString& path : folders.isEmpty() ? settings->startFolders() : folders) {
        const std::string folder = PathBar::normalize(path.toStdString());
        const int place = m_tabs.count();
        insertTab(m_tabs.open(Phones::canOpen(folder) ? folder : PathBar::homeDirectory(), place), place);
    }
    if (m_tabs.count() == 0) insertTab(m_tabs.open(PathBar::homeDirectory(), 0), 0);

    m_tabs.setCurrent(current >= 0 && current < m_tabs.count() ? current : 0);
    updateCurrent(nullptr);
}

void TabsController::showFolders(const QStringList& paths, bool reuseCurrent)
{
    std::vector<std::pair<QString, QString>> places;
    for (const QString& path : paths)
        if (Phones::canOpen(PathBar::normalize(path.toStdString()))) places.emplace_back(path, QString());
    showIn(places, reuseCurrent);
}

void TabsController::showItems(const QStringList& paths, bool reuseCurrent)
{
    std::vector<std::pair<QString, QString>> places;
    for (const QString& path : paths) {
        const std::string item = PathBar::normalize(path.toStdString());
        const QString folder = QString::fromStdString(PathBar::parent(item));
        if (std::none_of(places.begin(), places.end(), [&folder](const auto& place) { return place.first == folder; }))
            places.emplace_back(folder, QString::fromStdString(PathBar::baseName(item)));   // one tab for each folder
    }
    showIn(places, reuseCurrent);
}

void TabsController::showIn(const std::vector<std::pair<QString, QString>>& places, bool reuseCurrent)
{
    if (places.empty()) return;
    FolderSession* previous = currentSession();
    std::vector<FolderSession*> sessions;
    int last = m_tabs.current();
    for (std::size_t i = 0; i < places.size(); ++i) {
        if (i == 0 && reuseCurrent && previous) {
            sessions.push_back(previous);
            continue;
        }
        last = m_tabs.count();
        sessions.push_back(insertTab(m_tabs.open(PathBar::normalize(places[i].first.toStdString()), last), last));
    }
    m_tabs.setCurrent(last);
    updateCurrent(previous);
    // after the switch: a tab that becomes current reads its folder, and this reading has to be the one that counts
    for (std::size_t i = 0; i < places.size(); ++i) sessions[i]->showItem(places[i].first, places[i].second);
    emit activateRequested();
}

QStringList TabsController::folders() const
{
    QStringList paths;
    for (const FolderSession* session : m_sessions) paths << session->path();
    return paths;
}

int TabsController::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(m_sessions.size());
}

QVariant TabsController::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.row() >= m_tabs.count()) return {};
    switch (role) {
    case SessionRole: return QVariant::fromValue(m_sessions.at(index.row()));
    case IsCurrentRole: return index.row() == m_tabs.current();
    default: return {};
    }
}

QHash<int, QByteArray> TabsController::roleNames() const
{
    return {{SessionRole, "session"}, {IsCurrentRole, "isCurrent"}};
}

FolderSession* TabsController::currentSession() const
{
    return m_tabs.current() >= 0 ? m_sessions.at(m_tabs.current()) : nullptr;
}

FolderSession* TabsController::insertTab(const std::shared_ptr<Tab>& tab, int index)
{
    auto* session = new FolderSession(tab, SettingsController::instance()->showHidden(), this);
    connect(session, &FolderSession::message, this, &TabsController::message);
    connect(session, &FolderSession::chooseApp, this, &TabsController::chooseApp);
    session->setCutPaths(m_cutPaths);
    beginInsertRows({}, index, index);
    m_sessions.insert(index, session);
    endInsertRows();
    return session;
}

void TabsController::updateCurrent(FolderSession* previous)
{
    FolderSession* session = currentSession();
    if (previous && previous != session) previous->setActive(false);
    if (session) session->setActive(true);
    if (m_tabs.count() > 0) emit dataChanged(index(0), index(m_tabs.count() - 1), {IsCurrentRole});
    emit currentChanged();
}

void TabsController::selectTab(int index)
{
    if (index == m_tabs.current() || index < 0 || index >= m_tabs.count()) return;
    FolderSession* previous = currentSession();
    m_tabs.setCurrent(index);
    updateCurrent(previous);
}

void TabsController::newTab()
{
    FolderSession* previous = currentSession();
    const int place = m_tabs.current() + 1;
    insertTab(m_tabs.open(PathBar::homeDirectory(), place), place);
    m_tabs.setCurrent(place);
    updateCurrent(previous);
}

void TabsController::openInBackground(const QString& path)
{
    FolderSession* current = currentSession();
    const int place = m_tabs.current() + 1;
    insertTab(m_tabs.open(PathBar::normalize(path.toStdString()), place), place);
    updateCurrent(current);
}

void TabsController::openFolders(const QList<QUrl>& urls)
{
    m_openJob.start([this, urls](const BackgroundJob::Handle& handle) {              // a server or phone may not answer
        std::vector<std::string> folders;
        for (const QUrl& url : urls) {
            const QString local = url.adjusted(QUrl::StripTrailingSlash).toLocalFile();
            if (local.isEmpty()) continue;                       // not a local file
            const std::string path = PathBar::normalize(local.toStdString());
            if (PathBar::isDirectory(path)) folders.push_back(path);
        }
        handle.post([this, folders] {
            QMetaObject::invokeMethod(this, [this, folders] { openInTabs(folders); }, Qt::QueuedConnection);
        });
    });
}

void TabsController::openInTabs(const std::vector<std::string>& folders)
{
    FolderSession* previous = currentSession();
    int opened = -1;
    for (const std::string& path : folders) {
        opened = m_tabs.count();
        insertTab(m_tabs.open(path, opened), opened);
    }
    if (opened < 0) {
        emit message(QStringLiteral("Only folders can be opened in a tab."));
        return;
    }
    m_tabs.setCurrent(opened);
    updateCurrent(previous);
}

void TabsController::closeTab(int index)
{
    if (index < 0 || index >= m_tabs.count()) return;
    if (m_tabs.count() == 1) {
        QCoreApplication::quit();
        return;
    }

    FolderSession* previous = currentSession();
    FolderSession* closing = m_sessions.at(index);
    closing->stop();

    beginRemoveRows({}, index, index);
    m_tabs.close(index);
    m_sessions.removeAt(index);
    endRemoveRows();

    closing->deleteLater();
    updateCurrent(previous == closing ? nullptr : previous);
    emit reopenChanged();
}

void TabsController::closeCurrent()
{
    closeTab(m_tabs.current());
}

void TabsController::nextTab()
{
    selectTab((m_tabs.current() + 1) % m_tabs.count());
}

void TabsController::previousTab()
{
    selectTab((m_tabs.current() + m_tabs.count() - 1) % m_tabs.count());
}

void TabsController::moveTab(int from, int to)
{
    if (from == to || from < 0 || to < 0 || from >= m_tabs.count() || to >= m_tabs.count()) return;
    beginMoveRows({}, from, from, {}, to > from ? to + 1 : to);
    m_tabs.move(from, to);
    m_sessions.move(from, to);
    endMoveRows();
    updateCurrent(currentSession());
}

void TabsController::setCutPaths(const QStringList& paths)
{
    m_cutPaths = paths;
    for (FolderSession* session : m_sessions) session->setCutPaths(paths);
}

void TabsController::reopenTab()
{
    if (!m_tabs.canReopen()) return;
    FolderSession* previous = currentSession();
    const int place = m_tabs.reopenIndex();
    insertTab(m_tabs.reopen(), place);
    m_tabs.setCurrent(place);
    updateCurrent(previous);
    emit reopenChanged();
}
