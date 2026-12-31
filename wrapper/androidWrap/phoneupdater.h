#pragma once
#include "tasks/backgroundjob.h"
#include "update/phoneupdate.h"

#include <QFile>
#include <QObject>
#include <QPointer>
#include <QSettings>
#include <QtQml/qqmlregistration.h>

class QNetworkReply;

// Android only (PhoneUpdater in QML): looks for a new version at every start, downloads it and opens Android's
// installer. PhoneUpdate decides; this does the network, the settings and the calls to Android.
class PhoneUpdater : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(QString title READ title NOTIFY changed)
    Q_PROPERTY(QString text READ text NOTIFY changed)
    Q_PROPERTY(QString notes READ notes NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(QString mainButton READ mainButton NOTIFY changed)
    Q_PROPERTY(QString closeButton READ closeButton NOTIFY changed)
    Q_PROPERTY(bool offersPage READ offersPage NOTIFY changed)
    Q_PROPERTY(bool offersSkip READ offersSkip NOTIFY changed)
    Q_PROPERTY(bool downloading READ downloading NOTIFY changed)
    Q_PROPERTY(int percent READ percent NOTIFY changed)
    Q_PROPERTY(QString checkText READ checkText NOTIFY changed)
    Q_PROPERTY(QString checkButton READ checkButton NOTIFY changed)
    Q_PROPERTY(bool checking READ checking NOTIFY changed)
    Q_PROPERTY(bool checkFailed READ checkFailed NOTIFY changed)

public:
    explicit PhoneUpdater(QObject* parent = nullptr);

    QString title() const { return QString::fromStdString(m_update.title()); }
    QString text() const { return QString::fromStdString(m_update.text()); }
    QString notes() const { return QString::fromStdString(m_update.notes()); }
    QString error() const { return QString::fromStdString(m_update.error()); }
    QString mainButton() const { return QString::fromStdString(m_update.mainButton()); }
    QString closeButton() const { return QString::fromStdString(m_update.closeButton()); }
    bool offersPage() const { return m_update.offersPage(); }
    bool offersSkip() const { return m_update.offersSkip(); }
    bool downloading() const { return m_update.downloading(); }
    int percent() const { return m_update.percent(); }
    QString checkText() const { return QString::fromStdString(m_update.checkText()); }
    QString checkButton() const { return QString::fromStdString(m_update.checkButton()); }
    bool checking() const { return m_update.check() == PhoneUpdate::Check::Checking; }
    bool checkFailed() const { return m_update.check() == PhoneUpdate::Check::Failed; }

    Q_INVOKABLE void start();
    Q_INVOKABLE void checkNow();
    Q_INVOKABLE void mainAction();
    Q_INVOKABLE void openPage();
    Q_INVOKABLE void skip();
    Q_INVOKABLE void cancel();

signals:
    void changed();
    void windowWanted();
    void windowDone();

private:
    void look(bool byHand);
    void download();
    void fetch();
    void finish();
    void goOn();
    void remember(const char* key, const QString& version);

    PhoneUpdate m_update;
    QSettings m_settings;
    QPointer<QNetworkReply> m_reply;
    QFile m_part;
    BackgroundJob m_job;
};
