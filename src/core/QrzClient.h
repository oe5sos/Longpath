#pragma once

// =================================================================
// src/core/QrzClient.h  (Longpath)
// =================================================================
//
// Source attribution (AetherSDR — GPLv3):
//
//   Copyright (C) 2024-2026  Jeremy (KK7GWY) / AetherSDR contributors
//       — per https://github.com/aethersdr/AetherSDR (GPLv3; see
//       LICENSE and About dialog for the live contributor list)
//
//   This file is a port of AetherSDR `src/core/QrzClient.{h,cpp}`
//   [@3a1f59e]. AetherSDR is licensed under the GNU General Public
//   License v3. Longpath is also GPLv3. Attribution follows GPLv3 §5
//   requirements.
//
// --- From NereusSDR src/gui/qrz/QrzClient.{h,cpp} [@5948bb241] ---
//
//   Copyright (C) 2026  Brian Sutton (W4KZO)
//   Copyright (C) 2026  J.J. Boyd (KG4VCF)
//       — NereusSDR, https://github.com/boydsoftprez/NereusSDR
//         (GPL-3.0-or-later). Upstream PR #824 (funsutton/feat/qrz-lookup),
//         released in NereusSDR v2026.12.0. The upstream file is marked
//         "NereusSDR-original" (no Thetis code in it).
//
//   Taken over into this client (2026-12-04): the hand-made query
//   encoding (qrzEncodeQuery), the fixed failure words that never quote
//   the request URL (qrzNetworkErrorText), the unreadable-reply rule, no
//   second login after "Connection refused", signIn() without a lookup,
//   restoreSession()/sessionExpired for "Stay logged in", the session
//   cache of found records, and the transport/endpoint seams for tests.
//   See docs/attribution/NEREUS-QRZ-PROVENANCE.md.
//
// =================================================================
// Modification history (Longpath):
//   2026-08-07 — Ported to NereusSDR by Martin Fischer, AI-assisted via
//                 Anthropic Claude (Cowork). Namespace change; the
//                 AetherSDR LogManager category becomes a local
//                 Q_LOGGING_CATEGORY; user agent renamed. Upstream
//                 bug-fix comments are preserved verbatim — they
//                 document failures that are silent until they bite.
//   2026-12-04 — NereusSDR QRZ-lookup pieces taken over (list above),
//                 kept on this one client so the Rotor/Log panel and the
//                 QRZ panel share one session key. Longpath's own signal
//                 shape (lookupSucceeded/lookupFailed keyed on the call)
//                 stays; the subscription notice is read with noticeFor().
//                 testLogin() no longer reads the reply twice (the second
//                 read was always empty, so a good login reported
//                 "Login rejected"). Martin Fischer (OE5SOS), AI-assisted
//                 via Anthropic Claude Code.
// =================================================================

#include "CallsignInfo.h"

#include <QHash>
#include <QList>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QObject>
#include <QQueue>
#include <QSet>
#include <QString>
#include <QUrl>

#include <functional>
#include <utility>

namespace Longpath {

// The query string sent to QRZ: each name=value with every byte outside
// A-Z a-z 0-9 - . _ ~ percent-encoded from UTF-8, so "+" is %2B and an
// existing "%41" goes out as %2541. (QUrlQuery leaves "+" alone, which
// the server reads as a space — a password with a "+" never logged in.)
QByteArray qrzEncodeQuery(const QList<std::pair<QString, QString>>& fields);

// What the operator sees when a request to QRZ fails. Fixed words built
// from the error code and HTTP status only, never from the request URL,
// which carries the password.
QString qrzNetworkErrorText(QNetworkReply::NetworkError error, int httpStatus);

// Minimal QRZ.com XML API client (https://xmldata.qrz.com/xml/current/).
//
// Handles the session-key lifecycle the API requires: log in once with
// username/password, reuse the returned key, and transparently
// re-login and retry when the server invalidates it (keys have no
// guaranteed lifetime and die on IP change). The key is memory-only
// unless the owner saves it (sessionKey()) and puts it back next run
// (restoreSession()) — then lookups run without a password, and a key
// QRZ drops is reported as sessionExpired instead of a silent re-login.
//
// One lookup in flight at a time; callers queue freely. A call found
// earlier in this run is answered from memory, with no request.
//
// Access note: full callsign detail from the XML interface requires a
// QRZ XML subscription. A non-subscriber login still returns a session
// key with limited fields, and the server says so in the session
// message — testLogin() hands that back so the UI can report it
// plainly rather than looking broken.
class QrzClient : public QObject {
    Q_OBJECT

public:
    enum class Error {
        Network,     // transport failure / timeout
        AuthFailed,  // bad username/password, or the session ended
        NotFound,    // callsign not in the QRZ database
        Provider,    // any other server-reported error
    };
    Q_ENUM(Error)

    explicit QrzClient(QObject* parent = nullptr);

    void setCredentials(const QString& username, const QString& password);
    bool hasCredentials() const
    {
        return !m_username.isEmpty() && !m_password.isEmpty();
    }
    QString username() const { return m_username; }

    // A session key from an earlier run. The username must already be
    // set. Lookups use it and send no password.
    void restoreSession(const QString& sessionKey);
    QString sessionKey() const { return m_sessionKey; }
    // A username and a session key, with or without a password.
    bool hasSession() const
    {
        return !m_username.isEmpty() && !m_sessionKey.isEmpty();
    }

    // Starts a session and stops: signedIn or signInFailed. With a
    // session already there, signedIn at once.
    void signIn();

    // Queue a lookup. Results arrive via lookupSucceeded/lookupFailed
    // keyed on the normalised call. A cached call answers on the next
    // turn of the event loop, never inside this call.
    void lookup(const QString& call);

    // The record found for `call` in this run, if any.
    bool cached(const QString& call, CallsignInfo* info) const;
    // QRZ's session message for the record found for `call` — the
    // "subscription required" sentence for a non-subscriber — or empty.
    QString noticeFor(const QString& call) const;
    // Forgets the records found so far. A new username does it too.
    void clearCache() { m_cache.clear(); }

    // Credential check for the settings dialog's Test button — logs in
    // without touching the client's stored session.
    void testLogin(const QString& username, const QString& password);

    // Replaces the HTTPS request. deliver(body, error) is called with
    // the reply body, or with an empty body and the reason it did not
    // arrive.
    using ReplyHandler = std::function<void(const QByteArray& body, const QString& error)>;
    using Transport = std::function<void(const QUrl& url, const ReplyHandler& deliver)>;
    void setTransportForTest(Transport transport) { m_transport = std::move(transport); }
    // Points the real network path at another server, such as a local
    // one in a test. The default is https://xmldata.qrz.com/xml/current/.
    void setEndpointForTest(const QUrl& endpoint) { m_endpoint = endpoint; }

    // Parsed subset of a QRZ XML response. Public (with parseXml) so
    // tests can pin the parser against real <QRZDatabase>-wrapped
    // shapes: the root-element bug fixed upstream in #4043 broke login
    // end-to-end and no test caught it.
    struct ParsedResponse {
        QString      sessionKey;
        QString      sessionError;
        QString      sessionMessage;
        QString      subExp;
        bool         hasCallsign{false};
        // Set when the body was not a whole QRZ document (cut off, not
        // XML). A reply that broke part way is no record and no session,
        // even if a Key was read before it broke.
        QString      parseError;
        CallsignInfo info;
    };
    static ParsedResponse parseXml(const QByteArray& xml);

signals:
    // `call` is the queried (normalised) form; `info.call` is QRZ's
    // canonical base call, which can differ for portable or prefixed
    // queries — consumers must key their state on `call`, not
    // info.call (upstream #3990).
    void lookupSucceeded(const QString& call,
                         const Longpath::CallsignInfo& info);
    void lookupFailed(const QString& call, Error error,
                      const QString& message);
    void loginTestFinished(bool ok, const QString& message);
    void signedIn();
    void signInFailed(const QString& message);
    // A new session key arrived from a login (for "Stay logged in").
    void sessionStarted();
    // The saved key was rejected and there is no password to sign in
    // again.
    void sessionExpired();

private:
    void request(const QList<std::pair<QString, QString>>& fields,
                 const ReplyHandler& done);
    QList<std::pair<QString, QString>> loginFields(const QString& user,
                                                   const QString& pass) const;
    void startNextLookup();
    void startLogin();
    void handleLoginReply(int generation, const QByteArray& body,
                          const QString& transportError);
    void handleLookupReply(int generation, const QString& call,
                           bool retriedAfterRelogin, const QByteArray& body,
                           const QString& transportError);
    void failAllPending(Error error, const QString& message);

    QNetworkAccessManager* m_nam{nullptr};
    Transport       m_transport;
    QUrl            m_endpoint{QStringLiteral("https://xmldata.qrz.com/xml/current/")};
    QString         m_username;
    QString         m_password;
    QString         m_sessionKey;      // memory-only unless the owner saves it
    QQueue<QString> m_pending;
    QSet<QString>   m_retriedAfterRelogin;
    bool            m_lookupInFlight{false};
    bool            m_loginInFlight{false};
    bool            m_signInPending{false};
    // Changes with the username or password; a reply started under other
    // credentials is dropped.
    int             m_generation{0};
    struct Cached {
        CallsignInfo info;
        QString      notice;
    };
    // Found records only, keyed on the normalised query; never "not
    // found" or an error.
    QHash<QString, Cached> m_cache;
};

} // namespace Longpath
