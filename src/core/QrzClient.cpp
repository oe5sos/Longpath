// =================================================================
// src/core/QrzClient.cpp  (Longpath)
// =================================================================
//
// Source attribution (AetherSDR — GPLv3):
//
//   Copyright (C) 2024-2026  Jeremy (KK7GWY) / AetherSDR contributors
//       — per https://github.com/aethersdr/AetherSDR (GPLv3; see
//       LICENSE and About dialog for the live contributor list)
//
//   This file is a port of AetherSDR `src/core/QrzClient.cpp`
//   [@3a1f59e]. AetherSDR is licensed under the GNU General Public
//   License v3. Longpath is also GPLv3. Attribution follows GPLv3 §5
//   requirements.
//
// --- From NereusSDR src/gui/qrz/QrzClient.cpp [@5948bb241] ---
//
//   Copyright (C) 2026  Brian Sutton (W4KZO)
//   Copyright (C) 2026  J.J. Boyd (KG4VCF)
//       — NereusSDR, https://github.com/boydsoftprez/NereusSDR
//         (GPL-3.0-or-later), PR #824, NereusSDR v2026.12.0.
//
// =================================================================
// Modification history (Longpath):
//   2026-08-07 — Ported to NereusSDR by Martin Fischer, AI-assisted via
//                 Anthropic Claude (Cowork). See QrzClient.h.
//   2026-12-04 — NereusSDR QRZ-lookup pieces taken over; see QrzClient.h.
//                 Martin Fischer (OE5SOS), AI-assisted via Anthropic
//                 Claude Code.
// =================================================================
#include "QrzClient.h"

#include <QLoggingCategory>

#include <QCoreApplication>
#include <QNetworkRequest>
#include <QPointer>
#include <QTimer>
#include <QUrl>
#include <QXmlStreamReader>

namespace Longpath {

namespace { Q_LOGGING_CATEGORY(lcQrz, "longpath.qrz") }


namespace {
constexpr int kTimeoutMs = 15000;

bool isSessionInvalidError(const QString& err)
{
    // Server strings per the XML spec: "Session Timeout", "Invalid session key".
    return err.contains(QLatin1String("session"), Qt::CaseInsensitive)
        && (err.contains(QLatin1String("timeout"), Qt::CaseInsensitive)
            || err.contains(QLatin1String("invalid"), Qt::CaseInsensitive));
}

// From NereusSDR QrzClient.cpp [@5948bb241]: QRZ refusing the connection
// is not a dropped key, and logging in again would only be refused again.
bool isRefused(const QString& err)
{
    return err.contains(QLatin1String("Connection refused"), Qt::CaseInsensitive);
}

QString unreadableText()
{
    return QrzClient::tr("QRZ returned an unreadable reply.");
}

QString enterAccountText()
{
    return QrzClient::tr("Enter your QRZ username and password.");
}

QString sessionEndedText()
{
    return QrzClient::tr("QRZ ended the session. Sign in again.");
}

// From NereusSDR QrzClient.cpp [@5948bb241] (quietLookup/handleLookup):
// a non-subscriber gets no Message, only SubExp "non-subscriber".
QString noticeOf(const QrzClient::ParsedResponse& resp)
{
    if (!resp.sessionMessage.isEmpty()
        && !resp.sessionMessage.startsWith(QLatin1String("Subscription: "))) {
        return resp.sessionMessage;
    }
    if (resp.subExp.compare(QLatin1String("non-subscriber"), Qt::CaseInsensitive) == 0) {
        return QrzClient::tr("A QRZ XML subscription is required for the full record.");
    }
    return {};
}
} // namespace

// From NereusSDR QrzClient.cpp [@5948bb241] qrzEncodeQuery.
QByteArray qrzEncodeQuery(const QList<std::pair<QString, QString>>& fields)
{
    // QUrlQuery leaves "+" alone, which the server reads as a space, and
    // takes "%41" as already encoded. toPercentEncoding encodes every byte
    // but the unreserved set, so the server decodes exactly what was typed.
    QByteArray query;
    for (const auto& field : fields) {
        if (!query.isEmpty()) {
            query += '&';
        }
        query += QUrl::toPercentEncoding(field.first);
        query += '=';
        query += QUrl::toPercentEncoding(field.second);
    }
    return query;
}

// From NereusSDR QrzClient.cpp [@5948bb241] qrzNetworkErrorText.
QString qrzNetworkErrorText(QNetworkReply::NetworkError error, int httpStatus)
{
    if (httpStatus >= 400) {
        return QrzClient::tr("QRZ answered with error %1. Try again later.").arg(httpStatus);
    }
    switch (error) {
    case QNetworkReply::OperationCanceledError:
    case QNetworkReply::TimeoutError:
        return QrzClient::tr("QRZ did not answer in time.");
    case QNetworkReply::SslHandshakeFailedError:
        return QrzClient::tr("Could not make a secure connection to QRZ.");
    case QNetworkReply::HostNotFoundError:
    case QNetworkReply::ConnectionRefusedError:
    case QNetworkReply::RemoteHostClosedError:
    case QNetworkReply::TemporaryNetworkFailureError:
    case QNetworkReply::NetworkSessionFailedError:
    case QNetworkReply::UnknownNetworkError:
        return QrzClient::tr("Could not reach QRZ. Check the internet connection.");
    default:
        break;
    }
    return QrzClient::tr("Could not reach QRZ.");
}

QrzClient::QrzClient(QObject* parent)
    : QObject(parent)
{
}

void QrzClient::setCredentials(const QString& username, const QString& password)
{
    if (username == m_username && password == m_password)
        return;
    if (username != m_username) {
        m_cache.clear();   // another operator's records are not ours
    }
    m_username = username;
    m_password = password;
    m_sessionKey.clear();  // force fresh login with the new credentials
    ++m_generation;        // a login still on its way is for the old ones
    m_loginInFlight = false;
    m_signInPending = false;
    // Lookups that were waiting for the old login go on with the new
    // credentials, or hear that there are none.
    if (!m_pending.isEmpty() && !m_lookupInFlight) {
        if (hasCredentials()) {
            startNextLookup();
        } else {
            failAllPending(Error::AuthFailed, enterAccountText());
        }
    }
}

void QrzClient::restoreSession(const QString& sessionKey)
{
    m_sessionKey = sessionKey.trimmed();
}

bool QrzClient::cached(const QString& call, CallsignInfo* info) const
{
    const auto it = m_cache.constFind(Callsigns::normalized(call));
    if (it == m_cache.constEnd()) {
        return false;
    }
    if (info) { *info = it->info; }
    return true;
}

QString QrzClient::noticeFor(const QString& call) const
{
    return m_cache.value(Callsigns::normalized(call)).notice;
}

void QrzClient::request(const QList<std::pair<QString, QString>>& fields,
                        const ReplyHandler& done)
{
    QUrl url = m_endpoint;
    url.setQuery(QString::fromLatin1(qrzEncodeQuery(fields)), QUrl::StrictMode);
    if (m_transport) {
        m_transport(url, done);
        return;
    }
    if (!m_nam) {
        m_nam = new QNetworkAccessManager(this);
    }
    QNetworkRequest req{url};
    req.setHeader(QNetworkRequest::UserAgentHeader,
                  QStringLiteral("Longpath/%1").arg(QCoreApplication::applicationVersion()));
    req.setTransferTimeout(kTimeoutMs);
    QNetworkReply* reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [reply, done] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            // Never errorString(): for an HTTP error it quotes the request
            // URL, and the login URL carries the password.
            const int status =
                reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            done(QByteArray{}, qrzNetworkErrorText(reply->error(), status));
            return;
        }
        done(reply->readAll(), QString{});
    });
}

QList<std::pair<QString, QString>> QrzClient::loginFields(const QString& user,
                                                          const QString& pass) const
{
    return {
        {QStringLiteral("username"), user},
        {QStringLiteral("password"), pass},
        {QStringLiteral("agent"),
         QStringLiteral("Longpath%1").arg(QCoreApplication::applicationVersion())}};
}

void QrzClient::signIn()
{
    if (hasSession()) {
        emit signedIn();
        return;
    }
    if (!hasCredentials()) {
        emit signInFailed(enterAccountText());
        return;
    }
    m_signInPending = true;
    startLogin();
}

void QrzClient::lookup(const QString& call)
{
    const QString norm = Callsigns::normalized(call);
    if (norm.isEmpty())
        return;
    if (const auto it = m_cache.constFind(norm); it != m_cache.constEnd()) {
        // The same call twice in one run asks QRZ once (NereusSDR
        // [@5948bb241]). Answered on the next turn: callers mark the
        // lookup as running AFTER calling lookup(), and a synchronous
        // answer would be painted over by that mark.
        const CallsignInfo info = it->info;
        QTimer::singleShot(0, this, [this, norm, info] {
            emit lookupSucceeded(norm, info);
        });
        return;
    }
    if (!hasCredentials() && !hasSession()) {
        emit lookupFailed(norm, Error::AuthFailed, enterAccountText());
        return;
    }
    if (!m_pending.contains(norm))
        m_pending.enqueue(norm);
    startNextLookup();
}

void QrzClient::startNextLookup()
{
    if (m_lookupInFlight || m_loginInFlight || m_pending.isEmpty())
        return;
    if (m_sessionKey.isEmpty()) {
        if (!hasCredentials()) {
            // A restored session that QRZ dropped, and no password to
            // sign in again with.
            emit sessionExpired();
            failAllPending(Error::AuthFailed, sessionEndedText());
            return;
        }
        startLogin();
        return;
    }

    const QString call = m_pending.dequeue();
    m_lookupInFlight = true;

    const bool retried = m_retriedAfterRelogin.contains(call);
    const int generation = m_generation;
    request({{QStringLiteral("s"), m_sessionKey},
             {QStringLiteral("callsign"), call}},
            [this, generation, call, retried](const QByteArray& body,
                                               const QString& error) {
        handleLookupReply(generation, call, retried, body, error);
    });
}

void QrzClient::startLogin()
{
    if (m_loginInFlight)
        return;
    m_loginInFlight = true;
    const int generation = m_generation;
    request(loginFields(m_username, m_password),
            [this, generation](const QByteArray& body, const QString& error) {
        handleLoginReply(generation, body, error);
    });
}

void QrzClient::failAllPending(Error error, const QString& message)
{
    m_retriedAfterRelogin.clear();   // all pending are failing — don't leak retry flags (#3990)
    while (!m_pending.isEmpty())
        emit lookupFailed(m_pending.dequeue(), error, message);
}

void QrzClient::handleLoginReply(int generation, const QByteArray& body,
                                 const QString& transportError)
{
    if (generation != m_generation) {
        return;   // credentials changed meanwhile; this login was for the old ones
    }
    m_loginInFlight = false;
    const bool signIn = m_signInPending;
    m_signInPending = false;

    auto failAll = [this, signIn](Error error, const QString& message) {
        qCWarning(lcQrz) << "QRZ login failed:" << message;
        if (signIn) { emit signInFailed(message); }
        failAllPending(error, message);
    };

    if (!transportError.isEmpty()) {
        failAll(Error::Network, transportError);
        return;
    }

    const ParsedResponse resp = parseXml(body);
    // A cut-off or broken reply is not a session, even if a Key was read
    // before it broke. (NereusSDR [@5948bb241])
    if (!resp.parseError.isEmpty()) {
        failAll(Error::Provider, unreadableText());
        return;
    }
    if (resp.sessionKey.isEmpty()) {
        const QString msg = resp.sessionError.isEmpty()
            ? tr("QRZ did not start a session.")
            : resp.sessionError;
        failAll(Error::AuthFailed, msg);
        return;
    }

    m_sessionKey = resp.sessionKey;
    qCDebug(lcQrz) << "QRZ session established";
    emit sessionStarted();
    if (signIn) { emit signedIn(); }
    startNextLookup();
}

void QrzClient::handleLookupReply(int generation, const QString& call,
                                  bool retriedAfterRelogin, const QByteArray& body,
                                  const QString& transportError)
{
    if (generation != m_generation) {
        // Asked under credentials that are gone. Whoever is waiting for
        // this call still hears that it failed.
        m_lookupInFlight = false;
        m_retriedAfterRelogin.remove(call);
        emit lookupFailed(call, Error::AuthFailed, enterAccountText());
        startNextLookup();
        return;
    }
    m_lookupInFlight = false;

    if (!transportError.isEmpty()) {
        m_retriedAfterRelogin.remove(call);   // don't leak the retry flag (#3990)
        emit lookupFailed(call, Error::Network, transportError);
        startNextLookup();
        return;
    }

    ParsedResponse resp = parseXml(body);

    // A reply that broke part way would show a partial card.
    // (NereusSDR [@5948bb241])
    if (!resp.parseError.isEmpty()) {
        m_retriedAfterRelogin.remove(call);
        emit lookupFailed(call, Error::Provider, unreadableText());
        startNextLookup();
        return;
    }

    // A response without our session key means the server invalidated it.
    // Re-login once and retry this callsign; a second failure is terminal
    // for this lookup (avoids a login loop on flapping sessions).
    if (resp.sessionKey.isEmpty() || isSessionInvalidError(resp.sessionError)) {
        m_sessionKey.clear();
        if (!retriedAfterRelogin && !resp.hasCallsign
            && !isRefused(resp.sessionError)) {
            if (!hasCredentials()) {
                // Restored session, no password: say so instead of
                // trying to log in with nothing. (NereusSDR [@5948bb241])
                m_retriedAfterRelogin.remove(call);
                emit sessionExpired();
                emit lookupFailed(call, Error::AuthFailed,
                                  resp.sessionError.isEmpty() ? sessionEndedText()
                                                              : resp.sessionError);
                failAllPending(Error::AuthFailed, sessionEndedText());
                return;
            }
            qCDebug(lcQrz) << "QRZ session expired; re-authenticating for" << call;
            m_retriedAfterRelogin.insert(call);
            m_pending.prepend(call);
            startNextLookup();
            return;
        }
    } else {
        m_sessionKey = resp.sessionKey;
    }

    m_retriedAfterRelogin.remove(call);
    if (resp.hasCallsign && resp.info.isValid()) {
        resp.info.fetchedUtc = QDateTime::currentSecsSinceEpoch();
        m_cache.insert(call, Cached{resp.info, noticeOf(resp)});
        emit lookupSucceeded(call, resp.info);
    } else {
        const QString err = resp.sessionError.isEmpty()
            ? QStringLiteral("No data returned") : resp.sessionError;
        const bool notFound = err.contains(QLatin1String("not found"), Qt::CaseInsensitive);
        emit lookupFailed(call, notFound ? Error::NotFound : Error::Provider, err);
    }
    startNextLookup();
}

void QrzClient::testLogin(const QString& username, const QString& password)
{
    request(loginFields(username, password),
            [this](const QByteArray& body, const QString& transportError) {
        // Diagnosis logging. Without this a failing login is a dead end
        // for anyone who cannot reproduce it: the dialog can only show
        // a sentence, and the sentence is derived from a body we never
        // see. Warning level so it appears without setting a rule.
        // The request carried the password; the RESPONSE does not, so
        // logging the body is safe.
        qCWarning(lcQrz).noquote()
            << "QRZ login test — transport:"
            << (transportError.isEmpty() ? QStringLiteral("ok") : transportError)
            << "| body:" << QString::fromUtf8(body.left(400));

        if (!transportError.isEmpty()) {
            emit loginTestFinished(false, transportError);
            return;
        }
        // 2026-12-04: parse the body already read above. A second
        // readAll() was always empty, so every test said "Login rejected".
        const ParsedResponse resp = parseXml(body);
        if (!resp.parseError.isEmpty()) {
            emit loginTestFinished(false, unreadableText());
        } else if (resp.sessionKey.isEmpty()) {
            emit loginTestFinished(false, resp.sessionError.isEmpty()
                ? QStringLiteral("Login rejected") : resp.sessionError);
        } else {
            // SubExp arrives in sessionMessage when the server sends it —
            // "non-subscriber" logins still get a key but limited fields.
            emit loginTestFinished(true, resp.sessionMessage);
        }
    });
}

QrzClient::ParsedResponse QrzClient::parseXml(const QByteArray& xml)
{
    ParsedResponse resp;
    QXmlStreamReader r(xml);

    enum class Block { None, Session, Callsign, Other };
    Block block = Block::None;
    bool hasLat = false, hasLon = false;   // require BOTH before trusting geo (#3990)

    while (!r.atEnd()) {
        const QXmlStreamReader::TokenType tok = r.readNext();
        if (tok == QXmlStreamReader::EndElement) {
            const auto name = r.name();
            if (name == QLatin1String("Session") || name == QLatin1String("Callsign")
                || name == QLatin1String("DXCC")) {
                block = Block::None;
            }
            continue;
        }
        if (tok == QXmlStreamReader::StartElement) {
            const auto name = r.name();
            if (name == QLatin1String("Session")) { block = Block::Session; continue; }
            if (name == QLatin1String("Callsign")) {
                block = Block::Callsign;
                resp.hasCallsign = true;
                continue;
            }
            // A DXCC block's <name> is a country, not a surname (NereusSDR
            // [@5948bb241] treats it as its own section).
            if (name == QLatin1String("DXCC")) { block = Block::Other; continue; }
            if (block == Block::None)
                continue;  // outside any recognized block (e.g. the <QRZDatabase> root) —
                           // readElementText() would read to ITS end tag and swallow every
                           // child, including <Session>/<Callsign>, before we ever see them

            const QString text = r.readElementText(QXmlStreamReader::SkipChildElements).trimmed();
            if (block == Block::Session) {
                if (name == QLatin1String("Key"))          resp.sessionKey = text;
                else if (name == QLatin1String("Error"))   resp.sessionError = text;
                else if (name == QLatin1String("Message")) resp.sessionMessage = text;
                else if (name == QLatin1String("SubExp"))  {
                    resp.subExp = text;
                    if (resp.sessionMessage.isEmpty())
                        resp.sessionMessage = QStringLiteral("Subscription: %1").arg(text);
                }
            } else if (block == Block::Callsign) {
                CallsignInfo& i = resp.info;
                if (name == QLatin1String("call"))          i.call = text.toUpper();
                else if (name == QLatin1String("fname"))    i.firstName = text;
                else if (name == QLatin1String("name"))     i.lastName = text;
                else if (name == QLatin1String("name_fmt")) i.nameFmt = text;
                else if (name == QLatin1String("attn"))     i.attn = text;
                else if (name == QLatin1String("addr1"))    i.street = text;
                else if (name == QLatin1String("addr2"))    i.city = text;
                else if (name == QLatin1String("state"))    i.state = text;
                else if (name == QLatin1String("zip"))      i.zip = text;
                else if (name == QLatin1String("country"))  i.country = text;
                else if (name == QLatin1String("county"))   i.county = text;
                else if (name == QLatin1String("grid"))     i.grid = text;
                else if (name == QLatin1String("geoloc"))   i.geoloc = text.trimmed().toLower();
                else if (name == QLatin1String("class"))    i.licenseClass = text;
                else if (name == QLatin1String("p_call"))   i.previousCall = text;
                else if (name == QLatin1String("qslmgr"))   i.qslMgr = text;
                else if (name == QLatin1String("email"))    i.email = text;
                else if (name == QLatin1String("url"))      i.url = text;
                else if (name == QLatin1String("image"))    i.imageUrl = text;
                else if (name == QLatin1String("lat")) {
                    bool ok = false;
                    const double v = text.toDouble(&ok);
                    if (ok) { i.latitude = v; hasLat = true; }
                } else if (name == QLatin1String("lon")) {
                    bool ok = false;
                    const double v = text.toDouble(&ok);
                    if (ok) { i.longitude = v; hasLon = true; }
                }
                else if (name == QLatin1String("lotw"))     i.lotw = (text == QLatin1String("1"));
                else if (name == QLatin1String("eqsl"))     i.eqsl = (text == QLatin1String("1"));
                else if (name == QLatin1String("mqsl"))     i.mailQsl = (text == QLatin1String("1"));
            }
        }
    }
    if (r.hasError()) {
        resp.parseError = r.errorString();
    }
    // lat without lon (or vice-versa) is useless — a valid lat with a missing
    // lon would otherwise leave a bogus (lat, 0.0). Require both. (#3990)
    // Lat and lon both exactly 0 are a blank location, not a station in the
    // Gulf of Guinea (NereusSDR QrzBeam.cpp [@5948bb241]).
    resp.info.hasLatLon = hasLat && hasLon
        && !(resp.info.latitude == 0.0 && resp.info.longitude == 0.0);
    return resp;
}

} // namespace Longpath
