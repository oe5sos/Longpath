// SPDX-License-Identifier: GPL-3.0-or-later
// QRZ lookup: session, encoded password, the shared cache and the panel
// card. Every QRZ answer comes from a scripted transport or a local
// QTcpServer; nothing here talks to xmldata.qrz.com.
//
// no-port-check: ported from NereusSDR tests/tst_qrz_lookup.cpp
// [@5948bb241] (NereusSDR-original, GPL-3.0-or-later), attributed below
// and in docs/attribution/NEREUS-QRZ-PROVENANCE.md.
//
// --- From NereusSDR tests/tst_qrz_lookup.cpp [@5948bb241] ---
//   Copyright (C) 2026  Brian Sutton (W4KZO)
//   Copyright (C) 2026  J.J. Boyd (KG4VCF)
//   Upstream history (condensed, authors as upstream names them):
//     2026-11-30  New — Brian Sutton (W4KZO), AI-assisted via xAI Grok.
//     2026-11-30  Review fixes, Remember password, JJ's shape change, QRZ
//                 position steers the rotor — J.J. Boyd (KG4VCF),
//                 AI-assisted via Anthropic Claude Code (Opus 5.5).
//     2026-12-01  Stay logged in — Brian Sutton (W4KZO), AI-assisted via
//                 xAI Grok; expired saved session — J.J. Boyd (KG4VCF),
//                 AI-assisted via Claude Code / Opus 5.5.
//
// Modification history (Longpath):
//   2026-12-04 — Ported by Martin Fischer (OE5SOS), AI-assisted via
//                 Anthropic Claude Code. Adapted to Longpath's API: one
//                 QrzClient (lookupSucceeded(call, info), noticeFor),
//                 cached answers arrive on the next event-loop turn, the
//                 password and session key in CredentialStore (the test
//                 build's in-memory vault), never in AppSettings; the
//                 photo through setPhotoLoaderForTest; Turn beam as a
//                 signal to the Rotor/Log panel. Not ported, because
//                 Longpath has no such part: awaitPosition /
//                 lookupQuietly (SpotBeamTurner), RotorCommandSink.

#include <QtTest/QtTest>

#include <QCheckBox>
#include <QCoreApplication>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QToolButton>
#include <QUrlQuery>

#include "core/AppSettings.h"
#include "core/CredentialStore.h"
#include "core/Maidenhead.h"
#include "core/QrzBeam.h"
#include "core/QrzClient.h"
#include "gui/applets/QrzApplet.h"

#include <cmath>

using namespace Longpath;

namespace {

const QByteArray kLogin = R"(<?xml version="1.0" ?>
<QRZDatabase version="1.34">
  <Session>
    <Key>abc123session</Key>
    <Count>2</Count>
    <SubExp>Wed Jan 1 12:34:03 2030</SubExp>
  </Session>
</QRZDatabase>)";

const QByteArray kCall = R"(<?xml version="1.0" ?>
<QRZDatabase version="1.34">
  <Callsign>
    <call>AA7BQ</call>
    <fname>FRED L</fname>
    <name>LLOYD</name>
    <addr2>SCOTTSDALE</addr2>
    <state>AZ</state>
    <country>United States</country>
    <addr1>8711 E PINNACLE PEAK RD</addr1>
    <zip>85255</zip>
    <grid>DM32af</grid>
    <lat>33.7</lat>
    <lon>-111.8</lon>
    <county>Maricopa</county>
    <land>United States</land>
    <class>E</class>
    <efdate>2001-01-02</efdate>
    <eqsl>1</eqsl>
    <lotw>0</lotw>
    <email>aa7bq@example.com</email>
    <url>https://www.qrz.com/db/aa7bq</url>
    <image>https://files.qrz.com/q/aa7bq/aa7bq.jpg</image>
    <cqzone>3</cqzone>
    <ituzone>2</ituzone>
    <future>ignored</future>
    <name_fmt>FRED "The Boss" LLOYD</name_fmt>
  </Callsign>
  <Session>
    <Key>abc123session</Key>
    <SubExp>Wed Jan 1 12:34:03 2030</SubExp>
  </Session>
</QRZDatabase>)";

const QByteArray kTimeout = R"(<?xml version="1.0" ?>
<QRZDatabase version="1.34">
  <Session>
    <Error>Session Timeout</Error>
  </Session>
</QRZDatabase>)";

const QByteArray kMissing = R"(<?xml version="1.0" ?>
<QRZDatabase version="1.34">
  <Session>
    <Error>Not found: g1srdd</Error>
    <Key>abc123session</Key>
  </Session>
</QRZDatabase>)";

const QByteArray kRefused = R"(<?xml version="1.0" ?>
<QRZDatabase version="1.34">
  <Session>
    <Error>Connection refused</Error>
  </Session>
</QRZDatabase>)";

const QByteArray kPartial = R"(<?xml version="1.0" ?>
<QRZDatabase version="1.34">
  <Callsign>
    <call>W1AW</call>
    <fname>ARRL</fname>
  </Callsign>
  <Session>
    <Key>abc123session</Key>
    <SubExp>non-subscriber</SubExp>
    <Message>A subscription is required to obtain the complete data</Message>
  </Session>
</QRZDatabase>)";

// A login reply cut off after its Key.
const QByteArray kCutLogin = R"(<?xml version="1.0" ?>
<QRZDatabase version="1.34">
  <Session>
    <Key>abc123session</Key>
)";

// A lookup reply cut off part way through the Callsign.
const QByteArray kCutCall = R"(<?xml version="1.0" ?>
<QRZDatabase version="1.34">
  <Callsign>
    <call>AA7BQ</call>
    <fname>FRED L</fname>
)";

struct Script {
    int logins = 0;
    int lookups = 0;
    QUrl loginUrl;
    QByteArray lookupBody = kCall;
    QByteArray loginBody = kLogin;
    bool refuseLogin = false;
};

QrzClient::Transport scripted(Script* script)
{
    return [script](const QUrl& url, const QrzClient::ReplyHandler& deliver) {
        const QUrlQuery query(url);
        if (query.hasQueryItem(QStringLiteral("username"))) {
            ++script->logins;
            script->loginUrl = url;
            deliver(script->refuseLogin ? kRefused : script->loginBody, QString{});
            return;
        }
        ++script->lookups;
        deliver(script->lookupBody, QString{});
    };
}

const QString kUser = QStringLiteral("W4KZO");
const QString kPasswordVault = QStringLiteral("qrz.password");
const QString kSessionVault = QStringLiteral("qrz.session");

QString degreeSign() { return QString(QChar(0x00B0)); }

QString agent()
{
    return QStringLiteral("Longpath") + QCoreApplication::applicationVersion();
}

// Signs the applet in through its own form.
void signInThroughForm(QrzApplet& applet)
{
    auto* user = applet.findChild<QLineEdit*>(QStringLiteral("qrzUsername"));
    auto* pass = applet.findChild<QLineEdit*>(QStringLiteral("qrzPassword"));
    auto* signIn = applet.findChild<QPushButton*>(QStringLiteral("qrzSignIn"));
    QVERIFY(user && pass && signIn);
    user->setText(kUser);
    pass->setText(QStringLiteral("secret"));
    signIn->click();
}

// No value anywhere in the settings file is the password.
bool settingsHold(const QString& secret)
{
    const AppSettings& s = AppSettings::instance();
    for (const QString& key : s.allKeys()) {
        if (s.value(key).toString().contains(secret)) {
            return true;
        }
    }
    return false;
}

GeoPoint gridCentre(const QString& grid)
{
    GeoPoint p;
    calculateLatLonFromGridSquare(grid, p.latitudeDeg, p.longitudeDeg);
    return p;
}

} // namespace

class TstQrzLookup : public QObject {
    Q_OBJECT
private slots:
    void init();
    void parse_reads_the_callsign_and_ignores_an_unknown_field();
    void login_then_lookup_fills_the_record();
    void password_is_encoded_in_the_login_url();
    void login_on_the_wire_is_encoded_and_an_http_error_hides_the_password();
    void cut_off_replies_fail();
    void session_timeout_logs_in_again_once();
    void not_found_does_not_log_in_again();
    void connection_refused_does_not_retry();
    void missing_credentials_does_not_call_qrz();
    void unreadable_reply_fails();
    void subscription_message_is_the_notice();
    void sign_in_does_not_look_up();
    void same_call_twice_asks_qrz_once();
    void applet_shows_the_record();
    void applet_shows_qrz_text_as_plain_text();
    void remember_password_off_by_default_saves_no_password();
    void remember_password_ticked_keeps_it_in_the_keychain();
    void remember_password_unticked_deletes_it();
    void stay_logged_in_reopens_on_the_session_key();
    void other_lookup_expiry_does_not_hide_the_next_panel_failure();
    void record_without_image_asks_for_no_photo_and_says_why();
    void lookup_routes_to_the_panel_only_with_credentials();
    void sign_in_form_opens_a_call_on_qrz_and_says_where_the_password_is_kept();
    void settings_menu_and_collapse_sit_in_the_head();
    void beam_position_prefers_lat_lon_then_grid();
    void beam_aim_fn31pr_to_jo65();
    void card_shows_the_beam_and_turns_the_rotor();
    void card_greys_turn_beam_with_the_reason();
};

void TstQrzLookup::init()
{
    AppSettings& s = AppSettings::instance();
    for (const char* key : {"QrzUsername", "QrzRememberPassword", "QrzStayLoggedIn",
                            "QrzPanelCollapsed", "StationGridSquare", "User/GridSquare"}) {
        s.remove(QString::fromLatin1(key));
    }
    for (const QString& user : {kUser, QStringLiteral("K1ABC")}) {
        CredentialStore::erase(kPasswordVault, user);
        CredentialStore::erase(kSessionVault, user);
    }
}

void TstQrzLookup::parse_reads_the_callsign_and_ignores_an_unknown_field()
{
    const auto reply = QrzClient::parseXml(kCall);
    QVERIFY(reply.parseError.isEmpty());
    QVERIFY(reply.hasCallsign);
    QCOMPARE(reply.sessionKey, QStringLiteral("abc123session"));
    QCOMPARE(reply.info.call, QStringLiteral("AA7BQ"));
    QCOMPARE(reply.info.nameFmt, QStringLiteral("FRED \"The Boss\" LLOYD"));
    QCOMPARE(reply.info.city, QStringLiteral("SCOTTSDALE"));
    QCOMPARE(reply.info.grid, QStringLiteral("DM32af"));
    QCOMPARE(reply.info.street, QStringLiteral("8711 E PINNACLE PEAK RD"));
    QCOMPARE(reply.info.zip, QStringLiteral("85255"));
    QVERIFY(reply.info.hasLatLon);
    QCOMPARE(reply.info.latitude, 33.7);
    QCOMPARE(reply.info.longitude, -111.8);
    QCOMPARE(reply.info.county, QStringLiteral("Maricopa"));
    QVERIFY(reply.info.eqsl);
    QVERIFY(!reply.info.lotw);
    QCOMPARE(reply.info.licenseClass, QStringLiteral("E"));
    QCOMPARE(reply.info.imageUrl, QStringLiteral("https://files.qrz.com/q/aa7bq/aa7bq.jpg"));
    // The DXCC section's <name> and the surname are not the same field.
    QCOMPARE(reply.info.lastName, QStringLiteral("LLOYD"));

    const auto missing = QrzClient::parseXml(kMissing);
    QVERIFY(!missing.hasCallsign);
    QCOMPARE(missing.sessionError, QStringLiteral("Not found: g1srdd"));
    QCOMPARE(missing.sessionKey, QStringLiteral("abc123session"));

    const auto timeout = QrzClient::parseXml(kTimeout);
    QVERIFY(timeout.sessionKey.isEmpty());
    QCOMPARE(timeout.sessionError, QStringLiteral("Session Timeout"));

    // Lat/lon both exactly 0 is a blank location, not the Gulf of Guinea.
    QByteArray zero = kCall;
    zero.replace("<lat>33.7</lat>", "<lat>0</lat>").replace("<lon>-111.8</lon>", "<lon>0</lon>");
    QVERIFY(!QrzClient::parseXml(zero).info.hasLatLon);
}

void TstQrzLookup::login_then_lookup_fills_the_record()
{
    Script script;
    QrzClient client;
    client.setTransportForTest(scripted(&script));
    client.setCredentials(kUser, QStringLiteral("secret"));
    QSignalSpy ready(&client, &QrzClient::lookupSucceeded);
    QSignalSpy failed(&client, &QrzClient::lookupFailed);
    client.lookup(QStringLiteral("aa7bq"));
    QCOMPARE(ready.count(), 1);
    QCOMPARE(failed.count(), 0);
    QCOMPARE(script.logins, 1);
    QCOMPARE(script.lookups, 1);
    QCOMPARE(ready.first().at(0).toString(), QStringLiteral("AA7BQ"));
    const auto record = ready.first().at(1).value<CallsignInfo>();
    QCOMPARE(record.call, QStringLiteral("AA7BQ"));
    QVERIFY(client.noticeFor(QStringLiteral("AA7BQ")).isEmpty());
}

void TstQrzLookup::password_is_encoded_in_the_login_url()
{
    // QUrlQuery leaves "+" (read by the server as a space) and takes "%41"
    // as already encoded. The bytes sent must decode to exactly this.
    Script script;
    QrzClient client;
    client.setTransportForTest(scripted(&script));
    client.setCredentials(kUser, QStringLiteral("a+b%41&c= d") + QChar(0x00E9));
    client.lookup(QStringLiteral("W1AW"));
    QCOMPARE(script.logins, 1);
    QCOMPARE(script.loginUrl.scheme(), QStringLiteral("https"));
    QCOMPARE(script.loginUrl.host(), QStringLiteral("xmldata.qrz.com"));
    QCOMPARE(script.loginUrl.path(), QStringLiteral("/xml/current/"));
    QCOMPARE(script.loginUrl.toEncoded(),
             QByteArray("https://xmldata.qrz.com/xml/current/"
                        "?username=W4KZO&password=a%2Bb%2541%26c%3D%20d%C3%A9&agent=")
                 + QUrl::toPercentEncoding(agent()));
    QCOMPARE(qrzEncodeQuery({{QStringLiteral("s"), QStringLiteral("k+1")},
                             {QStringLiteral("callsign"), QStringLiteral("VP2E/W1AW")}}),
             QByteArray("s=k%2B1&callsign=VP2E%2FW1AW"));
}

void TstQrzLookup::login_on_the_wire_is_encoded_and_an_http_error_hides_the_password()
{
    // A local stand-in for QRZ answers 503. Qt's own error text for that
    // quotes the request URL, password and all; the operator must see
    // fixed words instead.
    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost));
    QByteArray requestLine;
    connect(&server, &QTcpServer::newConnection, &server, [&server, &requestLine]() {
        QTcpSocket* socket = server.nextPendingConnection();
        connect(socket, &QTcpSocket::readyRead, socket, [socket, &requestLine]() {
            if (!requestLine.isEmpty() || !socket->canReadLine()) {
                return;
            }
            requestLine = socket->readLine().trimmed();
            socket->write("HTTP/1.1 503 Service Unavailable\r\n"
                          "Content-Length: 0\r\nConnection: close\r\n\r\n");
            socket->disconnectFromHost();
        });
    });
    QrzClient client;
    client.setEndpointForTest(
        QUrl(QStringLiteral("http://127.0.0.1:%1/xml/current/").arg(server.serverPort())));
    const QString password = QStringLiteral("a+b%41&c= d");
    client.setCredentials(kUser, password);
    QSignalSpy failed(&client, &QrzClient::signInFailed);
    client.signIn();
    QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 1, 10000);
    QCOMPARE(requestLine,
             QByteArray("GET /xml/current/?username=W4KZO&password=a%2Bb%2541%26c%3D%20d&agent=")
                 + QUrl::toPercentEncoding(agent()) + QByteArray(" HTTP/1.1"));
    const QString shown = failed.first().at(0).toString();
    QCOMPARE(shown, QStringLiteral("QRZ answered with error 503. Try again later."));
    QVERIFY(!shown.contains(QStringLiteral("a+b")));
    QVERIFY(!shown.contains(QStringLiteral("password")));
    QCOMPARE(qrzNetworkErrorText(QNetworkReply::HostNotFoundError, 0),
             QStringLiteral("Could not reach QRZ. Check the internet connection."));
    QCOMPARE(qrzNetworkErrorText(QNetworkReply::OperationCanceledError, 0),
             QStringLiteral("QRZ did not answer in time."));
}

void TstQrzLookup::cut_off_replies_fail()
{
    Script script;
    script.loginBody = kCutLogin;
    QrzClient client;
    client.setTransportForTest(scripted(&script));
    client.setCredentials(kUser, QStringLiteral("secret"));
    QSignalSpy in(&client, &QrzClient::signedIn);
    QSignalSpy inFailed(&client, &QrzClient::signInFailed);
    client.signIn();
    QCOMPARE(in.count(), 0);
    QCOMPARE(inFailed.count(), 1);
    QCOMPARE(inFailed.first().at(0).toString(), QStringLiteral("QRZ returned an unreadable reply."));

    Script cut;
    cut.lookupBody = kCutCall;
    QrzClient lookupClient;
    lookupClient.setTransportForTest(scripted(&cut));
    lookupClient.setCredentials(kUser, QStringLiteral("secret"));
    QSignalSpy ready(&lookupClient, &QrzClient::lookupSucceeded);
    QSignalSpy failed(&lookupClient, &QrzClient::lookupFailed);
    lookupClient.lookup(QStringLiteral("AA7BQ"));
    QCOMPARE(ready.count(), 0);
    QCOMPARE(failed.count(), 1);
    QCOMPARE(failed.first().at(2).toString(), QStringLiteral("QRZ returned an unreadable reply."));
    QCOMPARE(cut.logins, 1);
}

void TstQrzLookup::session_timeout_logs_in_again_once()
{
    int logins = 0;
    int lookups = 0;
    QrzClient client;
    client.setTransportForTest([&](const QUrl& url, const QrzClient::ReplyHandler& deliver) {
        const QUrlQuery query(url);
        if (query.hasQueryItem(QStringLiteral("username"))) {
            ++logins;
            deliver(kLogin, QString{});
            return;
        }
        ++lookups;
        deliver(lookups == 1 ? kTimeout : kCall, QString{});
    });
    client.setCredentials(kUser, QStringLiteral("secret"));
    QSignalSpy ready(&client, &QrzClient::lookupSucceeded);
    QSignalSpy failed(&client, &QrzClient::lookupFailed);
    client.lookup(QStringLiteral("AA7BQ"));
    QCOMPARE(failed.count(), 0);
    QCOMPARE(ready.count(), 1);
    QCOMPARE(logins, 2);
    QCOMPARE(lookups, 2);
    QCOMPARE(ready.first().at(1).value<CallsignInfo>().nameFmt,
             QStringLiteral("FRED \"The Boss\" LLOYD"));
}

void TstQrzLookup::not_found_does_not_log_in_again()
{
    Script script;
    script.lookupBody = kMissing;
    QrzClient client;
    client.setTransportForTest(scripted(&script));
    client.setCredentials(kUser, QStringLiteral("secret"));
    QSignalSpy failed(&client, &QrzClient::lookupFailed);
    client.lookup(QStringLiteral("G1SRDD"));
    QCOMPARE(script.logins, 1);
    QCOMPARE(script.lookups, 1);
    QCOMPARE(failed.count(), 1);
    QCOMPARE(failed.first().at(1).value<QrzClient::Error>(), QrzClient::Error::NotFound);
    QCOMPARE(failed.first().at(2).toString(), QStringLiteral("Not found: g1srdd"));
}

void TstQrzLookup::connection_refused_does_not_retry()
{
    Script script;
    script.refuseLogin = true;
    QrzClient client;
    client.setTransportForTest(scripted(&script));
    client.setCredentials(kUser, QStringLiteral("secret"));
    QSignalSpy failed(&client, &QrzClient::lookupFailed);
    client.lookup(QStringLiteral("W1AW"));
    QCOMPARE(script.logins, 1);
    QCOMPARE(script.lookups, 0);
    QCOMPARE(failed.count(), 1);
    QCOMPARE(failed.first().at(2).toString(), QStringLiteral("Connection refused"));
}

void TstQrzLookup::missing_credentials_does_not_call_qrz()
{
    int calls = 0;
    QrzClient client;
    client.setTransportForTest([&](const QUrl&, const QrzClient::ReplyHandler&) { ++calls; });
    QSignalSpy failed(&client, &QrzClient::lookupFailed);
    client.lookup(QStringLiteral("W1AW"));
    QCOMPARE(calls, 0);
    QCOMPARE(failed.count(), 1);
    QCOMPARE(failed.first().at(1).value<QrzClient::Error>(), QrzClient::Error::AuthFailed);
    QCOMPARE(failed.first().at(2).toString(), QStringLiteral("Enter your QRZ username and password."));
    // Longpath: an empty call is no request and no signal (the panel says
    // "Enter a callsign." itself).
    client.setCredentials(kUser, QStringLiteral("secret"));
    client.lookup(QString{});
    QCOMPARE(calls, 0);
    QCOMPARE(failed.count(), 1);
}

void TstQrzLookup::unreadable_reply_fails()
{
    QrzClient client;
    client.setTransportForTest([](const QUrl&, const QrzClient::ReplyHandler& deliver) {
        deliver(QByteArray("not xml"), QString{});
    });
    client.setCredentials(kUser, QStringLiteral("secret"));
    QSignalSpy failed(&client, &QrzClient::lookupFailed);
    client.lookup(QStringLiteral("W1AW"));
    QCOMPARE(failed.count(), 1);
    QCOMPARE(failed.first().at(2).toString(), QStringLiteral("QRZ returned an unreadable reply."));
}

void TstQrzLookup::subscription_message_is_the_notice()
{
    Script script;
    script.lookupBody = kPartial;
    QrzClient client;
    client.setTransportForTest(scripted(&script));
    client.setCredentials(kUser, QStringLiteral("secret"));
    QSignalSpy ready(&client, &QrzClient::lookupSucceeded);
    client.lookup(QStringLiteral("W1AW"));
    QCOMPARE(ready.count(), 1);
    QCOMPARE(ready.first().at(1).value<CallsignInfo>().firstName, QStringLiteral("ARRL"));
    QCOMPARE(client.noticeFor(QStringLiteral("W1AW")),
             QStringLiteral("A subscription is required to obtain the complete data"));
}

void TstQrzLookup::sign_in_does_not_look_up()
{
    Script script;
    QrzClient client;
    client.setTransportForTest(scripted(&script));
    client.setCredentials(kUser, QStringLiteral("secret"));
    QSignalSpy in(&client, &QrzClient::signedIn);
    QSignalSpy failed(&client, &QrzClient::signInFailed);
    client.signIn();
    QCOMPARE(in.count(), 1);
    QCOMPARE(failed.count(), 0);
    QCOMPARE(script.logins, 1);
    QCOMPARE(script.lookups, 0);
    client.signIn();
    QCOMPARE(script.logins, 1);
    QCOMPARE(in.count(), 2);
}

void TstQrzLookup::same_call_twice_asks_qrz_once()
{
    Script script;
    QrzClient client;
    client.setTransportForTest(scripted(&script));
    client.setCredentials(kUser, QStringLiteral("secret"));
    QSignalSpy ready(&client, &QrzClient::lookupSucceeded);
    client.lookup(QStringLiteral("aa7bq"));
    client.lookup(QStringLiteral(" AA7BQ "));
    // The cached answer comes on the next event-loop turn.
    QTRY_COMPARE(ready.count(), 2);
    QCOMPARE(script.lookups, 1);
    QCOMPARE(ready.at(1).at(1).value<CallsignInfo>().call, QStringLiteral("AA7BQ"));

    // "Not found" is not kept.
    Script missing;
    missing.lookupBody = kMissing;
    QrzClient other;
    other.setTransportForTest(scripted(&missing));
    other.setCredentials(kUser, QStringLiteral("secret"));
    other.lookup(QStringLiteral("G1SRDD"));
    other.lookup(QStringLiteral("G1SRDD"));
    QCOMPARE(missing.lookups, 2);

    // Sign-out and a new username forget the records.
    client.clearCache();
    client.lookup(QStringLiteral("AA7BQ"));
    QCOMPARE(script.lookups, 2);
    client.setCredentials(QStringLiteral("K1ABC"), QStringLiteral("secret"));
    client.lookup(QStringLiteral("AA7BQ"));
    QCOMPARE(script.lookups, 3);
}

void TstQrzLookup::applet_shows_the_record()
{
    Script script;
    QrzApplet applet(nullptr);
    applet.client()->setTransportForTest(scripted(&script));
    QStringList photos;
    applet.setPhotoLoaderForTest([&photos](const QString& url) { photos.append(url); });
    auto* pass = applet.findChild<QLineEdit*>(QStringLiteral("qrzPassword"));
    auto* call = applet.findChild<QLineEdit*>(QStringLiteral("qrzCall"));
    auto* button = applet.findChild<QPushButton*>(QStringLiteral("qrzLookupButton"));
    auto* name = applet.findChild<QLabel*>(QStringLiteral("qrzName"));
    auto* result = applet.findChild<QWidget*>(QStringLiteral("qrzResult"));
    QVERIFY(pass && call && button && name && result);
    applet.resize(420, 600);
    applet.show();
    // The login is the only view until the session starts.
    QVERIFY(!call->isVisible());
    QVERIFY(pass->isVisible());
    signInThroughForm(applet);
    QVERIFY(!pass->isVisible());
    QVERIFY(call->isVisible());
    QVERIFY(!result->isVisible());
    call->setText(QStringLiteral("aa7bq"));
    button->click();
    QTRY_COMPARE(name->text(), QStringLiteral("FRED \"The Boss\" LLOYD"));
    QVERIFY(result->isVisible());
    bool sawGrid = false;
    bool sawClass = false;
    bool sawEqsl = false;
    bool sawMail = false;
    for (QLabel* label : applet.findChildren<QLabel*>(QStringLiteral("qrzDetail"))) {
        if (label->text().contains(QStringLiteral("DM32af"))) { sawGrid = true; }
        if (label->text().contains(QStringLiteral("Extra"))) { sawClass = true; }
        if (label->text().contains(QStringLiteral("eQSL"))) { sawEqsl = true; }
        if (label->text().contains(QStringLiteral("mailto:aa7bq@example.com"))) { sawMail = true; }
    }
    QVERIFY(sawGrid);
    QVERIFY(sawClass);
    QVERIFY(sawEqsl);
    QVERIFY(sawMail);
    QCOMPARE(call->text(), QStringLiteral("AA7BQ"));
    // The photo comes from the XML <image>, nothing else.
    QCOMPARE(photos, QStringList{QStringLiteral("https://files.qrz.com/q/aa7bq/aa7bq.jpg")});
    QVERIFY(applet.photoReasonForTest().isEmpty());

    auto* clear = applet.findChild<QPushButton*>(QStringLiteral("qrzClearButton"));
    QVERIFY(clear);
    clear->click();
    QVERIFY(!result->isVisible());
    QVERIFY(call->text().isEmpty());
    QCOMPARE(applet.findChild<QLabel*>(QStringLiteral("qrzStatus"))->text(),
             QStringLiteral("Enter a callsign."));
    QVERIFY(!pass->isVisible());
    QCOMPARE(AppSettings::instance().value(QStringLiteral("QrzUsername")).toString(), kUser);
}

void TstQrzLookup::applet_shows_qrz_text_as_plain_text()
{
    // Whatever the call's owner typed on QRZ is shown as text, never markup.
    Script script;
    script.lookupBody = QByteArray(kCall)
                            .replace("<name_fmt>FRED \"The Boss\" LLOYD</name_fmt>",
                                     "<name_fmt>&lt;b&gt;FRED&lt;/b&gt;</name_fmt>")
                            .replace("<country>United States</country>",
                                     "<country>&lt;i&gt;Here&lt;/i&gt;</country>");
    QrzApplet applet(nullptr);
    applet.client()->setTransportForTest(scripted(&script));
    applet.setPhotoLoaderForTest([](const QString&) {});
    applet.client()->setCredentials(kUser, QStringLiteral("secret"));
    applet.lookup(QStringLiteral("AA7BQ"));
    auto* name = applet.findChild<QLabel*>(QStringLiteral("qrzName"));
    QVERIFY(name);
    QCOMPARE(name->text(), QStringLiteral("<b>FRED</b>"));
    QCOMPARE(name->textFormat(), Qt::PlainText);
    bool sawCountry = false;
    for (QLabel* label : applet.findChildren<QLabel*>(QStringLiteral("qrzDetail"))) {
        if (label->text() == QStringLiteral("<i>Here</i>")) {
            sawCountry = true;
            QCOMPARE(label->textFormat(), Qt::PlainText);
        }
    }
    QVERIFY(sawCountry);
}

void TstQrzLookup::remember_password_off_by_default_saves_no_password()
{
    Script script;
    QrzApplet applet(nullptr);
    applet.client()->setTransportForTest(scripted(&script));
    auto* remember = applet.findChild<QCheckBox*>(QStringLiteral("qrzRememberPassword"));
    QVERIFY(remember);
    QVERIFY(!remember->isChecked());
    signInThroughForm(applet);
    QCOMPARE(script.logins, 1);
    QCOMPARE(AppSettings::instance().value(QStringLiteral("QrzUsername")).toString(), kUser);
    QVERIFY(CredentialStore::retrieve(kPasswordVault, kUser).isEmpty());
    QVERIFY(!settingsHold(QStringLiteral("secret")));
    // The password still works for this session.
    QVERIFY(applet.client()->hasCredentials());
}

void TstQrzLookup::remember_password_ticked_keeps_it_in_the_keychain()
{
    Script script;
    QrzApplet applet(nullptr);
    applet.client()->setTransportForTest(scripted(&script));
    auto* remember = applet.findChild<QCheckBox*>(QStringLiteral("qrzRememberPassword"));
    QVERIFY(remember);
    remember->setChecked(true);
    QCOMPARE(AppSettings::instance().value(QStringLiteral("QrzRememberPassword")).toString(),
             QStringLiteral("True"));
    signInThroughForm(applet);
    QCOMPARE(CredentialStore::retrieve(kPasswordVault, kUser), QStringLiteral("secret"));
    // Longpath: the keychain, never the settings file.
    QVERIFY(!settingsHold(QStringLiteral("secret")));

    // A new panel starts ticked and with the saved password.
    QrzApplet again(nullptr);
    auto* rememberAgain = again.findChild<QCheckBox*>(QStringLiteral("qrzRememberPassword"));
    QVERIFY(rememberAgain && rememberAgain->isChecked());
    QVERIFY(again.client()->hasCredentials());
}

void TstQrzLookup::remember_password_unticked_deletes_it()
{
    Script script;
    QrzApplet applet(nullptr);
    applet.client()->setTransportForTest(scripted(&script));
    auto* remember = applet.findChild<QCheckBox*>(QStringLiteral("qrzRememberPassword"));
    QVERIFY(remember);
    remember->setChecked(true);
    signInThroughForm(applet);
    QVERIFY(!CredentialStore::retrieve(kPasswordVault, kUser).isEmpty());
    remember->setChecked(false);
    QVERIFY(CredentialStore::retrieve(kPasswordVault, kUser).isEmpty());
    QCOMPARE(AppSettings::instance().value(QStringLiteral("QrzRememberPassword")).toString(),
             QStringLiteral("False"));
}

void TstQrzLookup::stay_logged_in_reopens_on_the_session_key()
{
    Script script;
    QrzApplet applet(nullptr);
    applet.client()->setTransportForTest(scripted(&script));
    auto* stay = applet.findChild<QCheckBox*>(QStringLiteral("qrzStayLoggedIn"));
    QVERIFY(stay);
    QVERIFY(!stay->isChecked());
    stay->setChecked(true);
    QCOMPARE(AppSettings::instance().value(QStringLiteral("QrzStayLoggedIn")).toString(),
             QStringLiteral("True"));
    signInThroughForm(applet);
    QCOMPARE(script.logins, 1);
    QVERIFY(CredentialStore::retrieve(kPasswordVault, kUser).isEmpty());
    QCOMPARE(CredentialStore::retrieve(kSessionVault, kUser), QStringLiteral("abc123session"));
    QVERIFY(!settingsHold(QStringLiteral("abc123session")));
    stay->setChecked(false);
    QVERIFY(CredentialStore::retrieve(kSessionVault, kUser).isEmpty());
    stay->setChecked(true);
    QCOMPARE(CredentialStore::retrieve(kSessionVault, kUser), QStringLiteral("abc123session"));

    Script next;
    QrzApplet again(nullptr);
    again.client()->setTransportForTest(scripted(&next));
    again.show();
    QCOMPARE(next.logins, 0);
    auto* call = again.findChild<QLineEdit*>(QStringLiteral("qrzCall"));
    QVERIFY(call && call->isVisible());
    QVERIFY(!again.client()->hasCredentials());
    QVERIFY(again.client()->hasSession());
    again.lookup(QStringLiteral("AA7BQ"));
    QCOMPARE(next.logins, 0);
    QCOMPARE(next.lookups, 1);

    // QRZ ends the session: the key goes, the form comes back.
    next.lookupBody = kTimeout;
    again.lookup(QStringLiteral("W1AW"));
    QCOMPARE(next.logins, 0);
    QCOMPARE(next.lookups, 2);
    QVERIFY(CredentialStore::retrieve(kSessionVault, kUser).isEmpty());
    auto* form = again.findChild<QWidget*>(QStringLiteral("qrzAccountForm"));
    auto* status = again.findChild<QLabel*>(QStringLiteral("qrzLoginStatus"));
    QVERIFY(form && form->isVisible());
    QVERIFY(status);
    QCOMPARE(status->text(), QStringLiteral("QRZ ended the session. Sign in again."));
}

void TstQrzLookup::other_lookup_expiry_does_not_hide_the_next_panel_failure()
{
    // Upstream: the rotor's quiet lookup. Longpath: the Rotor/Log panel's
    // lookup on the same shared client.
    AppSettings::instance().setValue(QStringLiteral("QrzStayLoggedIn"), QStringLiteral("True"));
    AppSettings::instance().setValue(QStringLiteral("QrzUsername"), kUser);
    CredentialStore::store(kSessionVault, kUser, QStringLiteral("abc123session"));
    Script script;
    QrzApplet applet(nullptr);
    applet.client()->setTransportForTest(scripted(&script));
    applet.show();
    QVERIFY(applet.client()->hasSession());
    QVERIFY(!applet.client()->hasCredentials());

    script.lookupBody = kTimeout;
    applet.client()->lookup(QStringLiteral("W1AW"));
    QCOMPARE(script.logins, 0);
    auto* form = applet.findChild<QWidget*>(QStringLiteral("qrzAccountForm"));
    QVERIFY(form && form->isVisible());

    // The account dialog gives the client a password; the next panel
    // lookup fails, and the panel says so.
    applet.client()->setCredentials(kUser, QStringLiteral("secret"));
    script.lookupBody = kMissing;
    applet.lookup(QStringLiteral("G1SRDD"));
    QCOMPARE(script.logins, 1);
    auto* status = applet.findChild<QLabel*>(QStringLiteral("qrzStatus"));
    QVERIFY(status);
    QCOMPARE(status->text(), QStringLiteral("Not found: g1srdd"));
}

void TstQrzLookup::record_without_image_asks_for_no_photo_and_says_why()
{
    int requests = 0;
    int photoRequests = 0;
    QByteArray body = kCall;
    body.replace("<image>https://files.qrz.com/q/aa7bq/aa7bq.jpg</image>", "");
    QrzApplet applet(nullptr);
    applet.client()->setTransportForTest([&](const QUrl& url, const QrzClient::ReplyHandler& deliver) {
        ++requests;
        const QUrlQuery query(url);
        deliver(query.hasQueryItem(QStringLiteral("username")) ? kLogin : body, QString{});
    });
    applet.setPhotoLoaderForTest([&photoRequests](const QString&) { ++photoRequests; });
    applet.client()->setCredentials(kUser, QStringLiteral("secret"));
    applet.lookup(QStringLiteral("AA7BQ"));
    QCoreApplication::processEvents();
    auto* name = applet.findChild<QLabel*>(QStringLiteral("qrzName"));
    QVERIFY(name);
    QCOMPARE(name->text(), QStringLiteral("FRED \"The Boss\" LLOYD"));
    // Login and lookup only: no photo request, no callsign page.
    QCOMPARE(requests, 2);
    QCOMPARE(photoRequests, 0);
    QCOMPARE(applet.photoReasonForTest(), QStringLiteral("No photo on file at QRZ."));
    auto* open = applet.findChild<QPushButton*>(QStringLiteral("qrzOpenPage"));
    QVERIFY(open && open->isEnabled());

    // A non-subscriber record says the photo needs a subscription.
    QrzApplet partial(nullptr);
    Script script;
    script.lookupBody = kPartial;
    partial.client()->setTransportForTest(scripted(&script));
    partial.setPhotoLoaderForTest([&photoRequests](const QString&) { ++photoRequests; });
    partial.client()->setCredentials(kUser, QStringLiteral("secret"));
    partial.lookup(QStringLiteral("W1AW"));
    QCOMPARE(photoRequests, 0);
    QCOMPARE(partial.photoReasonForTest(),
             QStringLiteral("No photo: QRZ shares photos with XML subscribers only."));
    auto* notice = partial.findChild<QLabel*>(QStringLiteral("qrzNotice"));
    QVERIFY(notice);
    QCOMPARE(notice->text(), QStringLiteral("A subscription is required to obtain the complete data"));
}

void TstQrzLookup::lookup_routes_to_the_panel_only_with_credentials()
{
    QStringList panel;
    QList<QUrl> browser;
    const auto showPanel = [&panel](const QString& call) { panel.append(call); };
    const auto openUrl = [&browser](const QUrl& url) { browser.append(url); };

    // No login at all: the browser, at the same page as before the panel.
    QrzApplet applet(nullptr);
    QVERIFY(!applet.credentialsAvailable());
    routeQrzLookup(&applet, QStringLiteral("W1AW"), showPanel, openUrl);
    QVERIFY(panel.isEmpty());
    QCOMPARE(browser.size(), 1);
    QCOMPARE(browser.first(), QUrl(QStringLiteral("https://www.qrz.com/db/W1AW")));

    // No panel in this window: the browser too.
    routeQrzLookup(nullptr, QStringLiteral("W1AW"), showPanel, openUrl);
    QCOMPARE(browser.size(), 2);

    // A username alone is not enough.
    applet.client()->setCredentials(kUser, QString{});
    routeQrzLookup(&applet, QStringLiteral("W1AW"), showPanel, openUrl);
    QCOMPARE(browser.size(), 3);
    QVERIFY(panel.isEmpty());

    // Entered this session: the panel.
    applet.client()->setCredentials(kUser, QStringLiteral("secret"));
    routeQrzLookup(&applet, QStringLiteral("W1AW"), showPanel, openUrl);
    QCOMPARE(panel, QStringList{QStringLiteral("W1AW")});
    QCOMPARE(browser.size(), 3);

    // Remembered in the keychain: a new panel goes to the panel too.
    AppSettings::instance().setValue(QStringLiteral("QrzRememberPassword"), QStringLiteral("True"));
    AppSettings::instance().setValue(QStringLiteral("QrzUsername"), kUser);
    CredentialStore::store(kPasswordVault, kUser, QStringLiteral("secret"));
    QrzApplet fresh(nullptr);
    QVERIFY(fresh.credentialsAvailable());
    routeQrzLookup(&fresh, QStringLiteral("K1ABC"), showPanel, openUrl);
    QCOMPARE(panel.size(), 2);
    QCOMPARE(panel.last(), QStringLiteral("K1ABC"));
    QCOMPARE(browser.size(), 3);
}

void TstQrzLookup::sign_in_form_opens_a_call_on_qrz_and_says_where_the_password_is_kept()
{
    QrzApplet applet(nullptr);
    applet.show();
    auto* pass = applet.findChild<QLineEdit*>(QStringLiteral("qrzPassword"));
    auto* call = applet.findChild<QLineEdit*>(QStringLiteral("qrzBrowserCall"));
    auto* open = applet.findChild<QPushButton*>(QStringLiteral("qrzBrowserOpenPage"));
    auto* note = applet.findChild<QLabel*>(QStringLiteral("qrzRememberNote"));
    auto* stayNote = applet.findChild<QLabel*>(QStringLiteral("qrzStayNote"));
    QVERIFY(pass && call && open && note && stayNote);
    QVERIFY(pass->isVisible());
    QVERIFY(call->isVisible());
    QVERIFY(open->isVisible());
    QVERIFY(!open->isEnabled());
    call->setText(QStringLiteral("w1aw"));
    QVERIFY(open->isEnabled());
    QVERIFY(note->isVisible());
    // The test build's vault lives for the session only; on a Mac the
    // note names the login keychain. Neither says "settings file" as the
    // place the password is kept.
    QCOMPARE(note->text(), QStringLiteral("Kept for this session only — re-enter after a restart."));
    QVERIFY(stayNote->isVisible());
    QVERIFY(stayNote->text().contains(QStringLiteral("keychain")));

    // A lookup without an account says so and fills the browser call.
    applet.lookup(QStringLiteral("k1abc"));
    QCOMPARE(call->text(), QStringLiteral("K1ABC"));
    QVERIFY(pass->isVisible());
}

void TstQrzLookup::settings_menu_and_collapse_sit_in_the_head()
{
    QrzApplet applet(nullptr);
    QVERIFY(applet.hasExtendedSettings());
    auto* head = qobject_cast<QToolButton*>(applet.kopfleistenWidget());
    QVERIFY(head);
    QCOMPARE(head->objectName(), QStringLiteral("qrzCollapse"));
    applet.setCollapsed(true);
    QVERIFY(applet.isCollapsed());
    QCOMPARE(AppSettings::instance().value(QStringLiteral("QrzPanelCollapsed")).toString(),
             QStringLiteral("True"));
    // A lookup opens it again.
    applet.lookup(QStringLiteral("W1AW"));
    QVERIFY(!applet.isCollapsed());

    applet.client()->setCredentials(kUser, QStringLiteral("secret"));
    std::unique_ptr<QMenu> menu(applet.buildSettingsMenuForTest());
    QVERIFY(menu);
    QStringList texts;
    for (QAction* a : menu->actions()) {
        texts.append(a->text());
    }
    QVERIFY(texts.contains(QStringLiteral("Signed in as W4KZO")));
    QVERIFY(texts.contains(QStringLiteral("Stay logged in")));
    QVERIFY(texts.contains(QStringLiteral("Sign out")));
}

void TstQrzLookup::beam_position_prefers_lat_lon_then_grid()
{
    const CallsignInfo info = QrzClient::parseXml(kCall).info;
    const auto both = QrzBeam::position(info);
    QVERIFY(both.has_value());
    QCOMPARE(both->latitudeDeg, 33.7);
    QCOMPARE(both->longitudeDeg, -111.8);

    const GeoPoint jo65 = gridCentre(QStringLiteral("JO65"));
    CallsignInfo gridOnly;
    gridOnly.grid = QStringLiteral("JO65");
    for (const auto& [lat, lon, has] : {std::tuple{0.0, 0.0, false},
                                        std::tuple{0.0, 0.0, true},
                                        std::tuple{55.5, 12.0, false}}) {
        gridOnly.latitude = lat;
        gridOnly.longitude = lon;
        gridOnly.hasLatLon = has;
        const auto at = QrzBeam::position(gridOnly);
        QVERIFY(at.has_value());
        QCOMPARE(at->latitudeDeg, jo65.latitudeDeg);
        QCOMPARE(at->longitudeDeg, jo65.longitudeDeg);
    }
    QVERIFY(!QrzBeam::position(CallsignInfo{}).has_value());
    CallsignInfo bad;
    bad.grid = QStringLiteral("ZZ99");
    QVERIFY(!QrzBeam::position(bad).has_value());
}

void TstQrzLookup::beam_aim_fn31pr_to_jo65()
{
    const GeoPoint jo65 = gridCentre(QStringLiteral("JO65"));
    const auto aim = QrzBeam::aim(QStringLiteral("FN31pr"), jo65);
    QVERIFY(aim.has_value());
    // Upstream works 43.905 degrees and 6064.2 km on its sphere; Longpath's
    // BeamHeading uses R = 6371 km, so the distance is allowed a few km.
    QVERIFY2(std::abs(aim->shortPathDeg - 43.905) < 0.01, qPrintable(QString::number(aim->shortPathDeg)));
    QVERIFY(std::abs(aim->longPathDeg - std::fmod(aim->shortPathDeg + 180.0, 360.0)) < 1e-9);
    QVERIFY2(std::abs(aim->distanceKm - 6064.2) < 5.0, qPrintable(QString::number(aim->distanceKm)));
    const QString text = QrzBeam::aimText(*aim, QLocale(QLocale::English, QLocale::UnitedStates));
    QVERIFY2(text.startsWith(QStringLiteral("Beam 44%1 (long path 224%1), 6,0").arg(degreeSign())),
             qPrintable(text));
    QVERIFY(text.endsWith(QStringLiteral(" mi)")));
    QVERIFY(!QrzBeam::aim(QString{}, jo65).has_value());
    QVERIFY(!QrzBeam::aim(QStringLiteral("FN3"), jo65).has_value());
}

void TstQrzLookup::card_shows_the_beam_and_turns_the_rotor()
{
    Script script;
    QrzApplet applet(nullptr);
    applet.setStationGrid([] { return QStringLiteral("FN31pr"); });
    applet.setRotorAvailability([] { return QString{}; });
    applet.client()->setTransportForTest(scripted(&script));
    applet.setPhotoLoaderForTest([](const QString&) {});
    applet.show();
    signInThroughForm(applet);
    QSignalSpy turned(&applet, &QrzApplet::turnBeamRequested);
    applet.lookup(QStringLiteral("aa7bq"));

    auto* beam = applet.findChild<QLabel*>(QStringLiteral("qrzBeam"));
    auto* turn = applet.findChild<QPushButton*>(QStringLiteral("qrzTurnBeam"));
    auto* status = applet.findChild<QLabel*>(QStringLiteral("qrzBeamStatus"));
    QVERIFY(beam && turn && status);
    // AA7BQ's lat/lon, not the centre of DM32af.
    const auto aim = QrzBeam::aim(QStringLiteral("FN31pr"), GeoPoint{33.7, -111.8});
    QVERIFY(aim.has_value());
    QVERIFY(beam->isVisible());
    QCOMPARE(beam->text(), QrzBeam::aimText(*aim));
    QVERIFY(beam->text().startsWith(QStringLiteral("Beam 268") + degreeSign()));
    QVERIFY(turn->isVisible());
    QVERIFY(turn->isEnabled());
    QVERIFY(turn->toolTip().isEmpty());
    QVERIFY(!status->isVisible());

    turn->click();
    QCOMPARE(turned.count(), 1);
    QCOMPARE(turned.first().at(0).toDouble(), aim->shortPathDeg);
    QCOMPARE(turned.first().at(1).toString(), QStringLiteral("AA7BQ"));
}

void TstQrzLookup::card_greys_turn_beam_with_the_reason()
{
    Script script;
    QString grid = QStringLiteral("FN31pr");
    QString rotorReason;
    QrzApplet applet(nullptr);
    applet.setStationGrid([&grid] { return grid; });
    applet.client()->setTransportForTest(scripted(&script));
    applet.setPhotoLoaderForTest([](const QString&) {});
    applet.show();
    signInThroughForm(applet);
    auto* beam = applet.findChild<QLabel*>(QStringLiteral("qrzBeam"));
    auto* turn = applet.findChild<QPushButton*>(QStringLiteral("qrzTurnBeam"));
    auto* status = applet.findChild<QLabel*>(QStringLiteral("qrzBeamStatus"));
    QVERIFY(beam && turn && status);
    QSignalSpy turned(&applet, &QrzApplet::turnBeamRequested);

    // No rotor this window can turn (the default): greyed, never hidden.
    applet.lookup(QStringLiteral("AA7BQ"));
    QCoreApplication::processEvents();  // cached: next turn
    QVERIFY(turn->isVisible());
    QVERIFY(!turn->isEnabled());
    QCOMPARE(turn->toolTip(), QrzApplet::noRotorReason());
    QVERIFY(status->isVisible());
    QCOMPARE(status->text(), QrzApplet::noRotorReason());
    QVERIFY(beam->text().startsWith(QStringLiteral("Beam ")));

    applet.setRotorAvailability([&rotorReason] { return rotorReason; });
    QVERIFY(turn->isEnabled());

    // A record with no location.
    script.lookupBody = kPartial;
    applet.lookup(QStringLiteral("W1AW"));
    QVERIFY(!turn->isEnabled());
    QCOMPARE(turn->toolTip(), QrzApplet::noLocationReason());
    QCOMPARE(beam->text(), QStringLiteral("——"));

    // No grid square of ours.
    grid.clear();
    applet.lookup(QStringLiteral("AA7BQ"));
    QCoreApplication::processEvents();  // cached: next turn
    QVERIFY(!turn->isEnabled());
    QCOMPARE(turn->toolTip(), QrzApplet::noStationGridReason());
    QCOMPARE(beam->text(), QStringLiteral("——"));

    // The rotor's own reason.
    grid = QStringLiteral("FN31pr");
    rotorReason = QStringLiteral("Rotor is turning.");
    applet.lookup(QStringLiteral("AA7BQ"));
    QCoreApplication::processEvents();  // cached: next turn
    QVERIFY(!turn->isEnabled());
    QCOMPARE(turn->toolTip(), rotorReason);
    turn->click();
    QCOMPARE(turned.count(), 0);
}

QTEST_MAIN(TstQrzLookup)
#include "tst_qrz_lookup.moc"
