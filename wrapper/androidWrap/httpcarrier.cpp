#include "httpcarrier.h"

#include <QAuthenticator>
#include <QBuffer>
#include <QFile>
#include <QNetworkReply>
#include <QTimer>
#include <QUrl>

namespace {

constexpr int kCancelCheckMs = 100;

HttpFailure failureOf(QNetworkReply::NetworkError error)
{
    switch (error) {
    case QNetworkReply::NoError: return HttpFailure::None;
    case QNetworkReply::HostNotFoundError: return HttpFailure::NoServer;
    case QNetworkReply::ConnectionRefusedError: return HttpFailure::Refused;
    case QNetworkReply::TimeoutError:
    case QNetworkReply::OperationCanceledError: return HttpFailure::Silence;
    case QNetworkReply::SslHandshakeFailedError: return HttpFailure::Certificate;
    default: return HttpFailure::Other;
    }
}

} // namespace

HttpCarrier::HttpCarrier()
{
    m_thread.start();
    moveToThread(&m_thread);
}

HttpTransport HttpCarrier::transport()
{
    static HttpCarrier* carrier = new HttpCarrier;            // lives as long as the app
    return [](const HttpRequest& request) {
        auto shared = std::make_shared<HttpRequest>(request);
        auto answer = std::make_shared<std::promise<HttpResponse>>();
        auto future = answer->get_future();
        QMetaObject::invokeMethod(carrier, [shared, answer] { carrier->start(shared, answer); }, Qt::QueuedConnection);
        return future.get();
    };
}

void HttpCarrier::start(const std::shared_ptr<HttpRequest>& request, const std::shared_ptr<std::promise<HttpResponse>>& answer)
{
    if (!m_net) m_net = new QNetworkAccessManager(this);
    if (request->freshLogin) m_net->clearAccessCache();

    QNetworkRequest question {QUrl::fromEncoded(QByteArray::fromStdString(request->url))};
    question.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("ChaoticFiles"));
    question.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    question.setAttribute(QNetworkRequest::Http2AllowedAttribute, false);
    question.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    question.setTransferTimeout(request->silenceMs);
    for (const auto& [name, value] : request->headers) question.setRawHeader(QByteArray::fromStdString(name), QByteArray::fromStdString(value));

    auto fail = [answer](HttpFailure failure) { answer->set_value({0, {}, failure}); };
    QIODevice* body = nullptr;
    if (!request->uploadFile.empty()) {
        body = new QFile(QString::fromStdString(request->uploadFile));
    } else {
        auto* buffer = new QBuffer;
        buffer->setData(QByteArray::fromStdString(request->body));
        body = buffer;
    }
    if (!body->open(QIODevice::ReadOnly)) {
        delete body;
        return fail(HttpFailure::LocalFile);
    }
    QFile* target = nullptr;
    if (!request->downloadFile.empty()) {
        target = new QFile(QString::fromStdString(request->downloadFile));
        if (!target->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            delete body;
            delete target;
            return fail(HttpFailure::LocalFile);
        }
    }

    const bool sends = body->size() > 0 || request->method == "PUT";
    QNetworkReply* reply = m_net->sendCustomRequest(question, QByteArray::fromStdString(request->method), sends ? body : nullptr);
    body->setParent(reply);
    if (target) target->setParent(reply);
    auto broken = std::make_shared<HttpFailure>(HttpFailure::None);     // why this side ended it

    connect(m_net, &QNetworkAccessManager::authenticationRequired, reply, [reply, request](QNetworkReply* asking, QAuthenticator* login) {
        if (asking != reply || reply->property("asked").toBool() || (request->user.empty() && request->password.empty())) return;
        reply->setProperty("asked", true);                               // a second time means it was wrong
        login->setUser(QString::fromStdString(request->user));
        login->setPassword(QString::fromStdString(request->password));
    });
    const auto keep = [reply, target, broken] {
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (!target || status != 200) return;
        const QByteArray data = reply->readAll();
        if (target->write(data) == data.size()) return;
        *broken = HttpFailure::LocalFile;
        reply->abort();
    };
    if (target) connect(reply, &QNetworkReply::readyRead, reply, keep);
    if (request->bodyLimit > 0) connect(reply, &QNetworkReply::readyRead, reply, [reply, request, broken] {
        if (static_cast<std::size_t>(reply->bytesAvailable()) <= request->bodyLimit) return;
        *broken = HttpFailure::Other;
        reply->abort();
    });
    if (request->progress) {
        const auto tell = [request](qint64 done, qint64) { if (done > 0) request->progress(static_cast<std::uint64_t>(done)); };
        if (target) connect(reply, &QNetworkReply::downloadProgress, reply, tell);
        else connect(reply, &QNetworkReply::uploadProgress, reply, tell);
    }
    if (request->cancelled) {
        auto* timer = new QTimer(reply);
        connect(timer, &QTimer::timeout, reply, [reply, request, broken] {
            if (*broken != HttpFailure::None || !request->cancelled()) return;
            *broken = HttpFailure::Cancelled;
            reply->abort();
        });
        timer->start(kCancelCheckMs);
    }
    connect(reply, &QNetworkReply::finished, reply, [reply, target, keep, broken, answer] {
        HttpResponse response;
        response.status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (target) {
            if (*broken == HttpFailure::None) keep();
            if (!target->flush() && *broken == HttpFailure::None) *broken = HttpFailure::LocalFile;
            target->close();
        } else if (reply->isOpen()) {                                    // abort() closes it
            response.body = reply->readAll().toStdString();
        }
        response.failure = *broken;
        // an answer such as 404 is an error for Qt, but not a failure to answer
        const bool answered = response.status >= 300 || reply->error() == QNetworkReply::NoError;
        if (response.failure == HttpFailure::None && !answered) response.failure = failureOf(reply->error());
        reply->deleteLater();
        answer->set_value(std::move(response));
    });
}
