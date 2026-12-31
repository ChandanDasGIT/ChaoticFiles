#pragma once
#include "webdav/http.h"

#include <QNetworkAccessManager>
#include <QObject>
#include <QThread>

#include <future>
#include <memory>

// Carries the requests of WebDav over Qt's network, on a thread of its own, so the asking thread can simply wait.
class HttpCarrier : public QObject {
    Q_OBJECT

public:
    static HttpTransport transport();

private:
    HttpCarrier();
    void start(const std::shared_ptr<HttpRequest>& request, const std::shared_ptr<std::promise<HttpResponse>>& answer);

    QThread m_thread;
    QNetworkAccessManager* m_net = nullptr;
};
