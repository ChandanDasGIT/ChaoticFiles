#pragma once
#include "tasks/backgroundjob.h"

#include <QObject>
#include <QtQml/qqmlregistration.h>

// Android only (FileOpener in QML): hands a file to another app. One on a server is downloaded first.
class FileOpener : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)         // of a download, below 0 if there is none

public:
    double progress() const { return m_progress; }
    using QObject::QObject;

    Q_INVOKABLE void open(const QString& path);
    Q_INVOKABLE void openWith(const QString& path);      // always asks which app

signals:
    void progressChanged();
    void failed(const QString& title, const QString& text);

private:
    void start(const QString& path, bool choose);
    void setProgress(double progress);
    void hand(const QString& file, bool choose);

    double m_progress = -1;
    BackgroundJob m_job;
};
