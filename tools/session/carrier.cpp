// (c) Clayground Contributors - MIT License, see "LICENSE" file

#include "carrier.h"

#include <QNetworkProxy>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <utility>

namespace {
// The server holds a question back for 10 s
constexpr int kTimeoutMs = 20000;
} // namespace

HttpCarrier::HttpCarrier(const QUrl& server, QObject* parent)
    : Carrier(parent)
    , m_server(server)
{
    // A proxy set on the device would take requests to it out of the device
    m_net.setProxy(QNetworkProxy::NoProxy);
}

bool HttpCarrier::isAllowed(const QUrl& server)
{
    return server.isValid() && server.scheme() == QLatin1String("http")
        && server.host() == QLatin1String("127.0.0.1") && server.port() > 0
        && server.userInfo().isEmpty();
}

void HttpCarrier::ask(quint64 id, const Question& question)
{
    QNetworkRequest request(m_server.resolved(QUrl::fromEncoded(question.target)));
    request.setRawHeader("Clay-Nonce", question.nonce);
    if (!question.proof.isEmpty())
        request.setRawHeader("Clay-Proof", question.proof);
    request.setTransferTimeout(kTimeoutMs);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::ManualRedirectPolicy);
    auto* reply = m_net.get(request);
    m_open.insert(id, reply);
    connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    connect(reply, &QNetworkReply::finished, this, [this, id, reply] {
        m_open.remove(id);
        Answer answer;
        answer.code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        answer.proof = reply->rawHeader("Clay-Proof");
        answer.body = reply->readAll();
        if (reply->error() != QNetworkReply::NoError) {
            answer.error = reply->errorString();
            // Broken off halfway it still has the code of its first line
            if (answer.code == 200)
                answer.code = 0;
        }
        emit answered(id, answer);
    });
}

void HttpCarrier::drop()
{
    const auto open = std::exchange(m_open, {});
    for (auto* reply : open) {
        reply->disconnect(this);
        reply->abort();
    }
}

void HttpCarrier::forgetConnections()
{
    // The other connections kept open lead to the same server that is gone,
    // and each would cost another try
    m_net.clearConnectionCache();
}
