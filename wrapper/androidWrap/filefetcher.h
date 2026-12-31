#pragma once
#include "tasks/backgroundjob.h"

#include <QObject>
#include <QtQml/qqmlregistration.h>

// Android only (FileFetcher in QML): gives a file on the disk for one on a server. A file of the phone is given as it is.
class FileFetcher : public QObject {
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QString path READ path WRITE setPath NOTIFY pathChanged)       // empty for none
    Q_PROPERTY(bool ahead READ ahead WRITE setAhead NOTIFY aheadChanged)      // not looked at yet: nothing is downloaded for it
    Q_PROPERTY(QString file READ file NOTIFY fileChanged)                     // empty until it is there
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)         // below 0 if nothing has to be downloaded
    Q_PROPERTY(QString problem READ problem NOTIFY fileChanged)

public:
    using QObject::QObject;

    QString path() const { return m_path; }
    QString file() const { return m_file; }
    double progress() const { return m_progress; }
    QString problem() const { return m_problem; }
    bool ahead() const { return m_ahead; }
    void setPath(const QString& path);
    void setAhead(bool ahead);

signals:
    void pathChanged();
    void aheadChanged();
    void fileChanged();
    void progressChanged();

private:
    void look();
    void download();

    bool m_ahead = false;
    QString m_path, m_file, m_problem;
    double m_progress = -1;
    BackgroundJob m_job;
};
