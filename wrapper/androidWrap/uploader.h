#pragma once
#include "foldersession.h"
#include "transfer/uploadchoice.h"

#include <QObject>
#include <QStringList>
#include <QtQml/qqmlregistration.h>

// Android only (Uploader in QML): choosing what goes to a server, or where it goes there. The upload itself is a copy
// by OperationsController; while one runs, a notification keeps the app going in the background.
class Uploader : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(bool open READ open NOTIFY openChanged)                     // something is being chosen
    Q_PROPERTY(bool choosesPlace READ choosesPlace NOTIFY changed)     // a folder on a server, and not files of the phone
    Q_PROPERTY(bool browsing READ browsing NOTIFY changed)             // false: a server has to be chosen first
    Q_PROPERTY(FolderSession* session READ session NOTIFY sessionChanged)
    Q_PROPERTY(bool ready READ ready NOTIFY readyChanged)              // the upload can start
    Q_PROPERTY(QString summary READ summary NOTIFY readyChanged)
    Q_PROPERTY(QString hint READ hint NOTIFY changed)
    Q_PROPERTY(QString startText READ startText NOTIFY changed)

public:
    explicit Uploader(QObject* parent = nullptr);

    bool open() const { return m_choice.open(); }
    bool choosesPlace() const { return m_choice.choosesPlace(); }
    bool browsing() const { return m_choice.browsing(); }
    FolderSession* session() const { return m_session; }
    bool ready() const;
    QString summary() const;
    QString hint() const { return QString::fromStdString(m_choice.hint()); }
    QString startText() const { return QString::fromStdString(m_choice.startText()); }

    Q_INVOKABLE bool canUpload(const QStringList& paths) const;
    Q_INVOKABLE void chooseFiles(const QString& destination);
    Q_INVOKABLE void choosePlace(const QStringList& paths);
    Q_INVOKABLE bool takeServer(const QString& path);                  // false if it is not waiting for one
    Q_INVOKABLE void tap(int row);                                     // opens a folder, or ticks a file
    Q_INVOKABLE void tick(int row);
    Q_INVOKABLE void back();
    Q_INVOKABLE void close();
    Q_INVOKABLE void start();

signals:
    void openChanged();
    void changed();
    void sessionChanged();
    void readyChanged();

private:
    void takeShared();
    void show(const std::string& folder);
    void showUploads();

    UploadChoice m_choice;
    FolderSession* m_session = nullptr;    // the last one stays until the next, as the list still shows it while it closes
    QStringList m_shared;                  // addresses other apps gave
    bool m_notified = false;
};
