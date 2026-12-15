// Prüfstand: ins Logbuch SEHEN, vom Telefon aus.
//
// Zwei Longpath-eigene TCI-Befehle (2026-10-04), Gegenstück zu `log_qso:`:
//
//     log_last:<n>;   -> log_qso_zeile:<nr>,<datum>,<zeit>,<ruf>,<band>,
//                            <mode>,<rst_s>,<rst_r>,<freq mhz>,<submode>;
//                            je Kontakt (die letzten zwei seit 2026-12-05)
//                        log_last_ok:<anzahl>;
//     log_dup:<ruf>;  -> log_dup_ok:<ruf>,<anzahl>,<datum>,<zeit>,<band>,
//                            <mode>,<gleiches band 0|1>,<dupe 0|1>;
//
// Geprüft werden die Zusagen, auf denen die Seite aufbaut:
//
//   * Die ANZAHL in der Abschlusszeile stimmt mit den gesendeten Zeilen
//     überein. Daran hängt alles: die Seite zeigt eine Liste nur, wenn
//     beide gleich sind, weil eine kürzere Liste wie ein kürzeres Logbuch
//     aussieht und niemand es merkt.
//   * Der jüngste Kontakt steht ZUERST. Auf einem Telefon sieht man die
//     ersten drei Zeilen; stünden dort die ältesten, wäre die Liste
//     nutzlos und trotzdem nicht falsch.
//   * Ohne Anmeldung kommt nichts — auch keine Antwort.
//   * Abgeschaltet (TciAllowRemoteLog=False) wird abgelehnt, und zwar MIT
//     Grund. Wer im Logbuch lesen darf, sieht jedes Rufzeichen und jede
//     Zeit darin; das ist nicht weniger heikel als anhängen, und ein
//     stummes Nein ist von einem Defekt nicht zu unterscheiden.
//   * `log_last:` ist gedeckelt. `log_last:100000` würde die Steuerleitung
//     mit Zeilen füllen, hinter denen jede Bedienung wartet.
//
// Die Datei liegt im Prüf-Sandkasten (QStandardPaths-Testmodus), nicht im
// echten Logbuch: der Stand schreibt Kontakte, um sie danach zu lesen.

#ifdef HAVE_WEBSOCKETS

#include <QtTest>
#include "core/HoehenDaten.h"
#include "core/HttpAbruf.h"
#include <QTimer>
#include <QUrlQuery>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QTemporaryDir>
#include <QSignalSpy>
#include <QWebSocket>
#include <QDateTime>
#include <QFile>

#include "core/AppSettings.h"
#include "core/LogbookDatei.h"
#include <QUrl>
#include <QDir>
#include <QFileInfo>
#include "core/LogbuchBilder.h"
#include <QTimeZone>
#include "core/AdifLog.h"
#include "models/LogEntry.h"
#include "core/TciServer.h"
#include "TciBurstHelfer.h"

using Longpath::AppSettings;
using Longpath::TciServer;
namespace LogbookDatei = Longpath::LogbookDatei;

namespace {
constexpr char kToken[] = "PRUEFTOKEN1234";
}

class TestTciLogbuchLesen : public QObject {
    Q_OBJECT

private:
    QStringList m_antworten;

    bool aufbauen(TciServer& server, QWebSocket& client, bool loggenFrei,
                  bool anmelden = true)
    {
        AppSettings::instance().setValue(QStringLiteral("TciAllowRemoteLog"),
            loggenFrei ? QStringLiteral("True") : QStringLiteral("False"));
        if (!TciServer::setRemoteToken(QString::fromLatin1(kToken))) { return false; }
        if (!server.start(0)) { return false; }
        // Jede Verbindung als Netzverbindung behandeln — sonst greift die
        // Freigabe im Testlauf nie, weil alles über Loopback läuft.
        server.setTreatAllClientsAsRemoteForTest(true);

        connect(&client, &QWebSocket::textMessageReceived, this,
                [this](const QString& m) {
                    if (m.startsWith(QStringLiteral("log_")) || m.startsWith(QStringLiteral("sat_"))) {
                        m_antworten << m;
                    }
                });

        QSignalSpy verbunden(&client, &QWebSocket::connected);
        client.open(QUrl(QStringLiteral("ws://127.0.0.1:%1").arg(server.port())));
        if (!verbunden.wait(2000)) { return false; }
        if (!anmelden) { return true; }

        client.sendTextMessage(QStringLiteral("auth:%1;").arg(QLatin1String(kToken)));
        return TciTest::warteAufReady(client);
    }

    /// Wartet auf eine Zeile, die so anfängt — auf das EREIGNIS, nicht auf
    /// Millisekunden.
    bool warteAuf(const QString& anfang, int grenzeMs = 4000)
    {
        QElapsedTimer uhr; uhr.start();
        while (uhr.elapsed() < grenzeMs) {
            for (const QString& a : m_antworten) {
                if (a.startsWith(anfang)) { return true; }
            }
            QTest::qWait(25);
        }
        return false;
    }

    QStringList zeilenMit(const QString& anfang) const
    {
        QStringList l;
        for (const QString& a : m_antworten) {
            if (a.startsWith(anfang)) { l << a; }
        }
        return l;
    }

    /// Legt `n` Kontakte über `log_qso:` an — derselbe Weg, den das Telefon
    /// nimmt. Kein zweiter Schreiber im Prüfstand.
    bool eintragen(QWebSocket& client, const QStringList& rufe)
    {
        for (const QString& r : rufe) {
            m_antworten.clear();
            client.sendTextMessage(QStringLiteral("log_qso:%1;").arg(r));
            if (!warteAuf(QStringLiteral("log_qso_ok:"))) { return false; }
            // Eine Sekunde Abstand, damit die Zeiten unterscheidbar sind:
            // TIME_ON hat Sekundenauflösung, und bei gleicher Zeit könnte
            // die Reihenfolge nicht belegt werden.
            QTest::qWait(1100);
        }
        m_antworten.clear();
        return true;
    }

private slots:

    void init()
    {
        m_antworten.clear();
        QFile::remove(LogbookDatei::pfad());
    }

    void cleanup()
    {
        TciServer::setRemoteToken(QString());
        QFile::remove(LogbookDatei::pfad());
    }

    /// Der Normalfall: drei von fünf, jüngster zuerst, Anzahl stimmt.
    void dieLetztenKommenJuengsterZuerst()
    {
        TciServer server(nullptr);
        QWebSocket client;
        QVERIFY2(aufbauen(server, client, /*loggenFrei=*/true), "Aufbau gescheitert");
        QVERIFY(eintragen(client, {QStringLiteral("OE1AAA"),
                                   QStringLiteral("OE2BBB"),
                                   QStringLiteral("OE3CCC")}));

        client.sendTextMessage(QStringLiteral("log_last:2;"));
        QVERIFY2(warteAuf(QStringLiteral("log_last_ok:")), "Keine Abschlusszeile");

        const QStringList zeilen = zeilenMit(QStringLiteral("log_qso_zeile:"));
        const QStringList ende   = zeilenMit(QStringLiteral("log_last_ok:"));
        QCOMPARE(ende.size(), 1);
        QCOMPARE(zeilen.size(), 2);
        // Die Zusage, auf der die Seite aufbaut.
        QCOMPARE(ende.first(), QStringLiteral("log_last_ok:2;"));

        // Jüngster zuerst, und die Nummern beginnen bei 0.
        QVERIFY2(zeilen.at(0).contains(QStringLiteral("OE3CCC")),
                 qPrintable(zeilen.at(0)));
        QVERIFY2(zeilen.at(1).contains(QStringLiteral("OE2BBB")),
                 qPrintable(zeilen.at(1)));
        QVERIFY2(zeilen.at(0).startsWith(QStringLiteral("log_qso_zeile:0,")),
                 qPrintable(zeilen.at(0)));

        // Zehn Felder, wie die Seite sie liest (Freq und Submode seit
        // 2026-12-05). Ohne Funkgeraet ist die Frequenz unbekannt: leer,
        // nicht 0 -- die Seite zeigt dann einen Strich wie m_recent.
        const QStringList f =
            zeilen.at(0).mid(QStringLiteral("log_qso_zeile:").size())
                .chopped(1).split(QLatin1Char(','));
        QCOMPARE(f.size(), 10);
        QCOMPARE(f.at(3), QStringLiteral("OE3CCC"));
        QVERIFY2(f.at(1).size() == 8, qPrintable(f.at(1)));   // yyyymmdd
        QVERIFY2(f.at(2).size() == 6, qPrintable(f.at(2)));   // hhmmss
        QVERIFY2(f.at(8).isEmpty(), qPrintable(f.at(8)));
    }

    /// Frequenz und Submode kommen mit, wie RotorLogbookPanel sie zeigt.
    void frequenzUndSubmodeKommenMit()
    {
        Longpath::LogEntry e;
        e.call    = QStringLiteral("JA1QRS");
        e.band    = QStringLiteral("20m");
        e.mode    = QStringLiteral("MFSK");
        e.submode = QStringLiteral("FT4");
        e.freqMHz = 14.0805;
        e.timeOn  = QDateTime::currentDateTimeUtc();
        QVERIFY(LogbookDatei::anhaengen(e));

        TciServer server(nullptr);
        QWebSocket client;
        QVERIFY(aufbauen(server, client, /*loggenFrei=*/true));
        client.sendTextMessage(QStringLiteral("log_last:1;"));
        QVERIFY2(warteAuf(QStringLiteral("log_last_ok:")), "Keine Abschlusszeile");

        const QStringList zeilen = zeilenMit(QStringLiteral("log_qso_zeile:"));
        QCOMPARE(zeilen.size(), 1);
        const QStringList f =
            zeilen.at(0).mid(QStringLiteral("log_qso_zeile:").size())
                .chopped(1).split(QLatin1Char(','));
        QCOMPARE(f.size(), 10);
        QCOMPARE(f.at(3), QStringLiteral("JA1QRS"));
        QCOMPARE(f.at(5), QStringLiteral("MFSK"));
        QCOMPARE(f.at(8).toDouble(), 14.0805);
        QCOMPARE(f.at(9), QStringLiteral("FT4"));
    }

    /// Ein leeres Logbuch ist eine Antwort, kein Schweigen.
    void leeresLogbuchSagtNull()
    {
        TciServer server(nullptr);
        QWebSocket client;
        QVERIFY(aufbauen(server, client, /*loggenFrei=*/true));
        QVERIFY(!QFile::exists(LogbookDatei::pfad()));

        client.sendTextMessage(QStringLiteral("log_last:10;"));
        QVERIFY2(warteAuf(QStringLiteral("log_last_ok:")),
                 "Ein leeres Logbuch wurde mit Schweigen beantwortet");
        QCOMPARE(zeilenMit(QStringLiteral("log_qso_zeile:")).size(), 0);
        QCOMPARE(zeilenMit(QStringLiteral("log_last_ok:")).first(),
                 QStringLiteral("log_last_ok:0;"));
    }

    /// Ohne Anmeldung passiert NICHTS — auch keine Antwort.
    void ohneAnmeldungKeinBlickInsLogbuch()
    {
        TciServer server(nullptr);
        QWebSocket client;
        QVERIFY(aufbauen(server, client, /*loggenFrei=*/true, /*anmelden=*/false));

        client.sendTextMessage(QStringLiteral("log_last:10;"));
        client.sendTextMessage(QStringLiteral("log_dup:OE1AAA;"));
        QTest::qWait(600);   // "es darf nichts passieren" -> warten und sehen
        QVERIFY2(m_antworten.isEmpty(),
                 qPrintable(m_antworten.join(QLatin1Char(' '))));
    }

    /// Abgeschaltet heisst abgelehnt — aber MIT Grund, für beide Befehle.
    /// log_detail / log_edit / log_delete (2026-12-12): ein Kontakt aus
    /// der App bearbeitet und geloescht, wie Edit/Delete im Logbuch.
    void bearbeitenUndLoeschenAusDerApp()
    {
        const QDateTime t(QDate(2026, 12, 12), QTime(10, 20, 30), QTimeZone::UTC);
        for (const QString& r : {QStringLiteral("OE1AAA"), QStringLiteral("DL1BBB")}) {
            Longpath::LogEntry e;
            e.call = r; e.band = QStringLiteral("20m"); e.mode = QStringLiteral("SSB");
            e.timeOn = r == QStringLiteral("OE1AAA") ? t : t.addSecs(60);
            e.comment = QStringLiteral("alt");
            e.extras.append({QStringLiteral("APP_TEST_X"), QStringLiteral("bleibt")});
            QVERIFY(LogbookDatei::anhaengen(e));
        }
        TciServer server(nullptr);
        QSignalSpy geaendert(&server, &TciServer::logbuchGeaendert);
        QWebSocket client;
        QVERIFY(aufbauen(server, client, /*loggenFrei=*/true));
        const QString k = QStringLiteral("20261212,102030,OE1AAA,20m,SSB");

        client.sendTextMessage(QStringLiteral("log_detail:%1;").arg(k));
        QVERIFY(warteAuf(QStringLiteral("log_detail_ist:")));
        QVERIFY(zeilenMit(QStringLiteral("log_detail_ist:")).value(0).contains(QStringLiteral(",comment=alt;")));
        QVERIFY(zeilenMit(QStringLiteral("log_detail_ist:")).value(0).contains(QStringLiteral("utc=20261212102030")));

        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("log_edit:%1,comment=Neu%2C%20mit%20Komma,grid=jn78;").arg(k));
        QVERIFY2(warteAuf(QStringLiteral("log_edit_")), "keine Antwort");
        QCOMPARE(zeilenMit(QStringLiteral("log_edit_ok:")).value(0), QStringLiteral("log_edit_ok:OE1AAA;"));
        QCOMPARE(geaendert.count(), 1);
        QVector<Longpath::LogEntry> alle = Longpath::AdifLog::read(LogbookDatei::pfad());
        QCOMPARE(alle.size(), 2);
        QCOMPARE(alle.at(0).comment, QStringLiteral("Neu, mit Komma"));
        QCOMPARE(alle.at(0).gridSquare, QStringLiteral("JN78"));
        QCOMPARE(alle.at(1).comment, QStringLiteral("alt"));
        QCOMPARE(alle.at(0).extras.value(0).second, QStringLiteral("bleibt"));

        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("log_delete:20261212,999999,OE1AAA,20m,SSB;"));
        QVERIFY(warteAuf(QStringLiteral("log_delete_err:nicht gefunden")));

        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("log_delete:%1;").arg(k));
        QVERIFY(warteAuf(QStringLiteral("log_delete_ok:OE1AAA")));
        alle = Longpath::AdifLog::read(LogbookDatei::pfad());
        QCOMPARE(alle.size(), 1);
        QCOMPARE(alle.at(0).call, QStringLiteral("DL1BBB"));
        QCOMPARE(geaendert.count(), 2);
    }

    void bearbeitenGesperrt()
    {
        TciServer server(nullptr);
        QWebSocket client;
        QVERIFY(aufbauen(server, client, /*loggenFrei=*/false));
        client.sendTextMessage(QStringLiteral("log_delete:20261212,102030,OE1AAA,20m,SSB;"));
        QVERIFY(warteAuf(QStringLiteral("log_delete_err:nicht freigegeben")));
    }

    void abgeschaltetWirdAbgelehntUndGesagt()
    {
        TciServer server(nullptr);
        QWebSocket client;
        QVERIFY(aufbauen(server, client, /*loggenFrei=*/false));

        client.sendTextMessage(QStringLiteral("log_last:10;"));
        QVERIFY2(warteAuf(QStringLiteral("log_last_err:")),
                 "Eine abgelehnte Abfrage blieb stumm");
        QCOMPARE(zeilenMit(QStringLiteral("log_qso_zeile:")).size(), 0);

        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("log_dup:OE1AAA;"));
        QVERIFY2(warteAuf(QStringLiteral("log_dup_err:")),
                 "Eine abgelehnte Dupe-Frage blieb stumm");
    }

    /// log_seite (2026-12-09): Seite mit Versatz, Gesamtzahl, Suche;
    /// gesperrt wie log_last.
    void seiteMitVersatzUndSuche()
    {
        TciServer server(nullptr);
        QWebSocket client;
        QVERIFY2(aufbauen(server, client, /*loggenFrei=*/true), "Aufbau gescheitert");
        QVERIFY(eintragen(client, {QStringLiteral("OE1AAA"),
                                   QStringLiteral("DL2BBB"),
                                   QStringLiteral("OE3CCC")}));
        client.sendTextMessage(QStringLiteral("log_seite:1,1;"));
        QVERIFY2(warteAuf(QStringLiteral("log_seite_ok:")), "Keine Abschlusszeile");
        QCOMPARE(zeilenMit(QStringLiteral("log_seite_ok:")).first(), QStringLiteral("log_seite_ok:1,1,3;"));
        const QStringList z = zeilenMit(QStringLiteral("log_seite_zeile:"));
        QCOMPARE(z.size(), 1);
        QVERIFY2(z.first().startsWith(QStringLiteral("log_seite_zeile:1,")) && z.first().contains(QStringLiteral("DL2BBB")), qPrintable(z.first()));

        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("log_seite:0,50,oe;"));
        QVERIFY(warteAuf(QStringLiteral("log_seite_ok:")));
        QCOMPARE(zeilenMit(QStringLiteral("log_seite_ok:")).first(), QStringLiteral("log_seite_ok:0,2,2;"));
        QVERIFY(zeilenMit(QStringLiteral("log_seite_zeile:")).first().contains(QStringLiteral("OE3CCC")));
    }

    /// log_karte (2026-12-12): Punkte mit Locator, Zahl ohne Locator.
    void karteNurMitLocator()
    {
        const auto neu = [](const char* ruf, const char* loc, int tag) {
            Longpath::LogEntry e;
            e.call = QString::fromLatin1(ruf);
            e.gridSquare = QString::fromLatin1(loc);
            e.band = QStringLiteral("20m");
            e.mode = QStringLiteral("SSB");
            e.timeOn = QDateTime(QDate(2026, 12, tag), QTime(10, 0), QTimeZone::UTC);
            return e;
        };
        QVERIFY(LogbookDatei::anhaengen(neu("OE1AAA", "JN88ee", 1)));
        QVERIFY(LogbookDatei::anhaengen(neu("DL2BBB", "", 2)));
        {
            Longpath::LogEntry w = neu("W1AW", "FN31pr", 3);
            w.extras.append({QStringLiteral("LOTW_QSL_RCVD"), QStringLiteral("Y")});   // bestaetigt
            QVERIFY(LogbookDatei::anhaengen(w));
        }
        QVERIFY(LogbookDatei::anhaengen(neu("XX9X", "ZZ99", 4)));   // kein Locator
        {
            Longpath::LogEntry f = neu("JA1ZZZ", "PM95", 5);   // FT4 steht im ADIF als MFSK + SUBMODE
            f.mode = QStringLiteral("MFSK"); f.submode = QStringLiteral("FT4");
            QVERIFY(LogbookDatei::anhaengen(f));
            Longpath::LogEntry u = neu("G4AAA", "IO91", 6);    // USB bleibt SSB
            u.submode = QStringLiteral("USB");
            QVERIFY(LogbookDatei::anhaengen(u));
        }
        TciServer server(nullptr);
        QWebSocket client;
        QVERIFY2(aufbauen(server, client, /*loggenFrei=*/true), "Aufbau gescheitert");
        client.sendTextMessage(QStringLiteral("log_karte;"));
        QVERIFY2(warteAuf(QStringLiteral("log_karte_ist:")), "Keine Antwort");
        QCOMPARE(zeilenMit(QStringLiteral("log_karte_ist:")).first(),
                 QStringLiteral("log_karte_ist:6,2,IO91:G4AAA:20m:20261206:0:SSB|PM95:JA1ZZZ:20m:20261205:0:FT4|"
                                "FN31PR:W1AW:20m:20261203:1:SSB|JN88EE:OE1AAA:20m:20261201:0:SSB;"));
    }

    /// sat_sicht (2026-12-12): Satelliten fuer die QSO Map der App,
    /// Trennzeichen aus dem Namen genommen.
    void satellitenFuerDieKarte()
    {
        TciServer server(nullptr);
        server.setSatQuelle([]() {
            Longpath::SatelliteSight a; a.name = QStringLiteral("ISS (ZARYA)"); a.subLatDeg = 47.123; a.subLonDeg = -12.5;
            a.elevationDeg = 34.4; a.altitudeKm = 418.6;
            Longpath::SatelliteSight b; b.name = QStringLiteral("AO:91|x"); b.subLatDeg = -3; b.subLonDeg = 170.06;
            b.elevationDeg = 2.6; b.altitudeKm = 640;
            return QVector<Longpath::SatelliteSight>{a, b};
        });
        QWebSocket client;
        QVERIFY2(aufbauen(server, client, /*loggenFrei=*/false), "Aufbau gescheitert");
        client.sendTextMessage(QStringLiteral("sat_sicht;"));
        QVERIFY2(warteAuf(QStringLiteral("sat_sicht_ist:")), "Keine Antwort");
        QCOMPARE(zeilenMit(QStringLiteral("sat_sicht_ist:")).first(),
                 QStringLiteral("sat_sicht_ist:ISS (ZARYA):47.12:-12.50:34:419|AO91x:-3.00:170.06:3:640;"));
    }

    /// log_profil (2026-12-12): das Hoehenprofil eines 2-m-QSOs, Hoehen
    /// aus einer Attrappe statt OpenTopoData.
    void hoehenprofilAusDerApp()
    {
        QTemporaryDir cache;
        Longpath::LogEntry e;
        e.call = QStringLiteral("OE5XYZ");
        e.gridSquare = QStringLiteral("JN68PC");
        e.myGridSquare = QStringLiteral("JN67VV");
        e.band = QStringLiteral("2m");
        e.mode = QStringLiteral("SSB");
        e.freqMHz = 144.300;
        e.timeOn = QDateTime(QDate(2026, 12, 5), QTime(9, 30, 0), QTimeZone::UTC);
        QVERIFY(LogbookDatei::anhaengen(e));
        Longpath::LogEntry kw = e;
        kw.call = QStringLiteral("DL1KW"); kw.band = QStringLiteral("20m"); kw.freqMHz = 14.2;
        kw.timeOn = e.timeOn.addSecs(60);
        QVERIFY(LogbookDatei::anhaengen(kw));

        TciServer server(nullptr);
        int abrufe = 0;
        Longpath::HoehenAbruf& abruf = server.profilAbfrageForTest()->abruf();
        abruf.setCacheOrdner(cache.path());
        abruf.setAbruf([&abrufe](const QUrl& url, std::function<void(const Longpath::HttpAntwort&)> fertig) {
            ++abrufe;
            const int n = QUrlQuery(url).queryItemValue(QStringLiteral("locations")).split(QLatin1Char('|')).size();
            QJsonArray r;
            for (int i = 0; i < n; ++i) { r.append(QJsonObject{{QStringLiteral("elevation"), 400.0 + (i % 7)}}); }
            Longpath::HttpAntwort a;
            a.status = 200;
            a.body = QJsonDocument(QJsonObject{{QStringLiteral("status"), QStringLiteral("OK")},
                                               {QStringLiteral("results"), r}}).toJson();
            QTimer::singleShot(0, [fertig, a]() { fertig(a); });
        });
        QWebSocket client;
        QVERIFY2(aufbauen(server, client, /*loggenFrei=*/true), "Aufbau gescheitert");

        client.sendTextMessage(QStringLiteral("log_profil:20261205,093000,OE5XYZ,2m,SSB,12,8;"));
        QVERIFY2(warteAuf(QStringLiteral("log_profil_ok:"), 10000), "Kein Profil");
        QVERIFY(abrufe >= 1);
        const QStringList k = zeilenMit(QStringLiteral("log_profil_kopf:"));
        QCOMPARE(k.size(), 1);
        const QStringList f = k.first().mid(16).chopped(1).split(QLatin1Char(','));
        QCOMPARE(f.size(), 19);
        const int n = f.at(0).toInt();
        QVERIFY(n >= 2);
        QCOMPARE(f.at(4), QStringLiteral("12.0"));   // eigene Antenne wie verlangt
        QCOMPARE(f.at(5), QStringLiteral("8.0"));
        QCOMPARE(f.at(6), QStringLiteral("144.300"));
        const QStringList reihen = zeilenMit(QStringLiteral("log_profil_reihe:"));
        QCOMPARE(reihen.size(), 5);
        for (const QString& r : reihen) {
            QCOMPARE(r.section(QLatin1Char(','), 1).chopped(1).split(QLatin1Char(' ')).size(), n);
        }
        QCOMPARE(zeilenMit(QStringLiteral("log_profil_flags:")).first().count(QLatin1Char(',')), 2);
        QVERIFY(zeilenMit(QStringLiteral("log_profil_text:titel,OE5XYZ")).size() == 1);
        QCOMPARE(zeilenMit(QStringLiteral("log_profil_text:")).size(), 7);
        QCOMPARE(AppSettings::instance().value(QStringLiteral("ProfileAntennaHome")).toString(), QStringLiteral("12"));

        // Kurzwelle: abgelehnt mit Grund, kein Abruf.
        m_antworten.clear();
        const int vorher = abrufe;
        client.sendTextMessage(QStringLiteral("log_profil:20261205,093100,DL1KW,20m,SSB;"));
        QVERIFY(warteAuf(QStringLiteral("log_profil_err:")));
        QVERIFY(zeilenMit(QStringLiteral("log_profil_err:")).first().contains(QStringLiteral("2 m")));
        QCOMPARE(abrufe, vorher);
    }

    /// log_stats (2026-12-09): LogbookStats ueber das ganze Logbuch.
    void statistikWieLogbookStats()
    {
        TciServer server(nullptr);
        QWebSocket client;
        QVERIFY2(aufbauen(server, client, /*loggenFrei=*/true), "Aufbau gescheitert");
        QVERIFY(eintragen(client, {QStringLiteral("OE1AAA"), QStringLiteral("DL2BBB"), QStringLiteral("OE1AAA")}));
        client.sendTextMessage(QStringLiteral("log_stats;"));
        QVERIFY2(warteAuf(QStringLiteral("log_stats_ok:")), "Keine Abschlusszeile");
        const QStringList k = zeilenMit(QStringLiteral("log_stats_kopf:"));
        QCOMPARE(k.size(), 1);
        const QStringList f = k.first().mid(15).chopped(1).split(QLatin1Char(','));
        QCOMPARE(f.size(), 12);
        QCOMPARE(f.at(0), QStringLiteral("3"));   // total
        QCOMPARE(f.at(1), QStringLiteral("2"));   // calls
        QCOMPARE(f.at(5), QStringLiteral("3"));   // 7 Tage
        QCOMPARE(zeilenMit(QStringLiteral("log_stats_woche:")).size(), 1);
        QCOMPARE(zeilenMit(QStringLiteral("log_stats_woche:")).first().count(QLatin1Char(',')), 25);
        QCOMPARE(zeilenMit(QStringLiteral("log_stats_award:")).size(), 1);
        QVERIFY(!zeilenMit(QStringLiteral("log_stats_mode:")).isEmpty());
    }

    /// log_bilder (2026-12-14): die weiteren Seiten des Statistikdialogs.
    void bilderFuerDieApp()
    {
        TciServer server(nullptr);
        QWebSocket client;
        QVERIFY2(aufbauen(server, client, /*loggenFrei=*/true), "Aufbau gescheitert");
        {
            // Ohne Modell traegt log_qso kein Band ein -- darum die Datei
            // selbst: zwei Kontakte auf 20 m um 07 und 18 UTC.
            QFile f(LogbookDatei::pfad());
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("<EOH>\n"
                    "<CALL:6>OE1AAA<QSO_DATE:8>20261201<TIME_ON:6>070000<BAND:3>20m<MODE:3>SSB<EOR>\n"
                    "<CALL:6>DL2BBB<QSO_DATE:8>20261202<TIME_ON:6>180000<BAND:3>20m<MODE:3>SSB<EOR>\n");
        }

        client.sendTextMessage(QStringLiteral("log_bilder:bs;"));
        QVERIFY2(warteAuf(QStringLiteral("log_bilder_ok:bs")), "bs ohne Abschluss");
        int summe = 0;
        for (const QString& z : zeilenMit(QStringLiteral("log_bild_bs:"))) {
            const QStringList f = z.mid(12).chopped(1).split(QLatin1Char(','));
            QCOMPARE(f.size(), 25);
            for (int i = 1; i < f.size(); ++i) { summe += f.at(i).toInt(); }
        }
        QCOMPARE(summe, 2);
        QVERIFY(zeilenMit(QStringLiteral("log_bild_bs:20m,0,0,0,0,0,0,0,1,")).size() == 1);
        QCOMPARE(summe, Longpath::LogbuchBilder::bandStunde(Longpath::AdifLog::parse([] {
            QFile f(LogbookDatei::pfad()); f.open(QIODevice::ReadOnly); return f.readAll(); }())).gesamt);

        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("log_bilder:uhr;"));
        QVERIFY2(warteAuf(QStringLiteral("log_bilder_ok:uhr")), "uhr ohne Abschluss");
        QCOMPARE(zeilenMit(QStringLiteral("log_bild_uhr:")).size(), 6);
        QCOMPARE(zeilenMit(QStringLiteral("log_bild_uhr:")).first().count(QLatin1Char(',')), 24);
        QCOMPARE(zeilenMit(QStringLiteral("log_bild_uhr_info:")).size(), 1);

        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("log_bilder:rose;"));
        QVERIFY2(warteAuf(QStringLiteral("log_bilder_ok:rose")), "rose ohne Abschluss");
        QCOMPARE(zeilenMit(QStringLiteral("log_bild_rose:")).size(), 1);
        QCOMPARE(zeilenMit(QStringLiteral("log_bild_rose:")).first().count(QLatin1Char(',')), 37);

        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("log_bilder:wand;"));
        QVERIFY2(warteAuf(QStringLiteral("log_bilder_ok:wand")), "wand ohne Abschluss");
        QCOMPARE(zeilenMit(QStringLiteral("log_bild_wand_info:")).size(), 1);
    }

    void bilderGesperrt()
    {
        TciServer server(nullptr);
        QWebSocket client;
        QVERIFY(aufbauen(server, client, /*loggenFrei=*/false));
        client.sendTextMessage(QStringLiteral("log_bilder:bs;"));
        QVERIFY2(warteAuf(QStringLiteral("log_bilder_err:")), "Abgelehnte Bilder blieben stumm");
        QCOMPARE(zeilenMit(QStringLiteral("log_bilder_ok:")).size(), 0);
    }

    /// log_export (2026-12-09): dieselbe ADIF-Datei wie exportAdif, in Teilen.
    void exportAdifInTeilen()
    {
        TciServer server(nullptr);
        QWebSocket client;
        QVERIFY2(aufbauen(server, client, /*loggenFrei=*/true), "Aufbau gescheitert");
        QVERIFY(eintragen(client, {QStringLiteral("OE1AAA"), QStringLiteral("DL2BBB")}));
        client.sendTextMessage(QStringLiteral("log_export:adif,0;"));
        QVERIFY2(warteAuf(QStringLiteral("log_export_teil:")), "Kein Teil");
        const QString z = zeilenMit(QStringLiteral("log_export_teil:")).first();
        const QStringList f = z.mid(16).chopped(1).split(QLatin1Char(','));
        QCOMPARE(f.size(), 5);
        QCOMPARE(f.at(0), QStringLiteral("adif"));
        QCOMPARE(f.at(1), QStringLiteral("0"));
        QCOMPARE(f.at(2), QStringLiteral("1"));
        QCOMPARE(f.at(3), QStringLiteral("2"));
        const QString text = QString::fromUtf8(QByteArray::fromBase64(f.at(4).toLatin1()));
        QVERIFY2(text.startsWith(QStringLiteral("Longpath logbook\n<ADIF_VER:5>3.1.4 <PROGRAMID:8>Longpath <EOH>\n")), qPrintable(text.left(80)));
        // Juengster zuerst wie die Tabelle.
        QVERIFY(text.indexOf(QStringLiteral("DL2BBB")) < text.indexOf(QStringLiteral("OE1AAA")));
        QCOMPARE(Longpath::AdifLog::parse(text).size(), 2);

        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("log_export:csv,0;"));
        QVERIFY(warteAuf(QStringLiteral("log_export_teil:")));
        const QString c = zeilenMit(QStringLiteral("log_export_teil:")).first();
        QVERIFY(QString::fromUtf8(QByteArray::fromBase64(c.mid(16).chopped(1).split(QLatin1Char(',')).at(4).toLatin1())).contains(QStringLiteral("DL2BBB")));

        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("log_export:cbr,0;"));
        QVERIFY(warteAuf(QStringLiteral("log_export_teil:")));
        const QStringList cb = zeilenMit(QStringLiteral("log_export_teil:")).first().mid(16).chopped(1).split(QLatin1Char(','));
        const QString cbr = QString::fromUtf8(QByteArray::fromBase64(cb.at(4).toLatin1()));
        QVERIFY2(cbr.startsWith(QStringLiteral("START-OF-LOG: 3.0\nCREATED-BY: Longpath\n")), qPrintable(cbr.left(80)));
        QVERIFY(cbr.endsWith(QStringLiteral("END-OF-LOG:\n")));
        QCOMPARE(cbr.count(QStringLiteral("\nQSO: ")), 2);
        QCOMPARE(cb.at(3), QStringLiteral("2"));

        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("log_export:adif,7;"));
        QVERIFY(warteAuf(QStringLiteral("log_export_err:")));
    }

    void exportGesperrt()
    {
        TciServer server(nullptr);
        QWebSocket client;
        QVERIFY(aufbauen(server, client, /*loggenFrei=*/false));
        client.sendTextMessage(QStringLiteral("log_export:adif,0;"));
        QVERIFY2(warteAuf(QStringLiteral("log_export_err:")), "Ein abgelehnter Export blieb stumm");
        QCOMPARE(zeilenMit(QStringLiteral("log_export_teil:")).size(), 0);
    }

    void statistikGesperrt()
    {
        TciServer server(nullptr);
        QWebSocket client;
        QVERIFY(aufbauen(server, client, /*loggenFrei=*/false));
        client.sendTextMessage(QStringLiteral("log_stats;"));
        QVERIFY2(warteAuf(QStringLiteral("log_stats_err:")), "Eine abgelehnte Statistik blieb stumm");
        QCOMPARE(zeilenMit(QStringLiteral("log_stats_kopf:")).size(), 0);
    }

    void seiteGesperrtWieLogLast()
    {
        TciServer server(nullptr);
        QWebSocket client;
        QVERIFY(aufbauen(server, client, /*loggenFrei=*/false));
        client.sendTextMessage(QStringLiteral("log_seite:0,10;"));
        QVERIFY2(warteAuf(QStringLiteral("log_seite_err:")), "Eine abgelehnte Seite blieb stumm");
        QCOMPARE(zeilenMit(QStringLiteral("log_seite_zeile:")).size(), 0);
    }

    /// Die Obergrenze. `log_last:100000` darf die Steuerleitung nicht
    /// fluten — und `log_last:0` muss trotzdem etwas liefern, statt mit
    /// einer leeren Liste wie ein leeres Logbuch zu wirken.
    void dieAnzahlIstGedeckelt()
    {
        TciServer server(nullptr);
        QWebSocket client;
        QVERIFY(aufbauen(server, client, /*loggenFrei=*/true));
        QVERIFY(eintragen(client, {QStringLiteral("OE1AAA"),
                                   QStringLiteral("OE2BBB")}));

        client.sendTextMessage(QStringLiteral("log_last:100000;"));
        QVERIFY(warteAuf(QStringLiteral("log_last_ok:")));
        // Zwei Kontakte, also zwei Zeilen — der Deckel greift erst über 50,
        // belegt ist hier, dass die Zahl nicht durchgereicht wird.
        QCOMPARE(zeilenMit(QStringLiteral("log_qso_zeile:")).size(), 2);
        QCOMPARE(zeilenMit(QStringLiteral("log_last_ok:")).first(),
                 QStringLiteral("log_last_ok:2;"));

        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("log_last:0;"));
        QVERIFY(warteAuf(QStringLiteral("log_last_ok:")));
        QCOMPARE(zeilenMit(QStringLiteral("log_qso_zeile:")).size(), 2);

        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("log_last:Unfug;"));
        QVERIFY2(warteAuf(QStringLiteral("log_last_ok:")),
                 "Eine unlesbare Anzahl liess den Server schweigen");
        QCOMPARE(zeilenMit(QStringLiteral("log_qso_zeile:")).size(), 2);
    }

    /// Die Dupe-Frage: ein eingetragenes Rufzeichen ist bekannt, ein
    /// anderes nicht. Das ist der Satz, der einen Anruf entscheidet.
    void dupeFrageKenntDasEigeneLogbuch()
    {
        TciServer server(nullptr);
        QWebSocket client;
        QVERIFY(aufbauen(server, client, /*loggenFrei=*/true));
        QVERIFY(eintragen(client, {QStringLiteral("OE1AAA"),
                                   QStringLiteral("OE1AAA"),
                                   QStringLiteral("OE2BBB")}));

        client.sendTextMessage(QStringLiteral("log_dup:OE1AAA;"));
        QVERIFY(warteAuf(QStringLiteral("log_dup_ok:")));
        QStringList f = zeilenMit(QStringLiteral("log_dup_ok:")).first()
                            .mid(QStringLiteral("log_dup_ok:").size())
                            .chopped(1).split(QLatin1Char(','));
        QCOMPARE(f.size(), 8);
        QCOMPARE(f.at(0), QStringLiteral("OE1AAA"));
        QCOMPARE(f.at(1), QStringLiteral("2"));          // zweimal gearbeitet
        QVERIFY2(f.at(2).size() == 8, qPrintable(f.at(2)));

        // Kleinschreibung fragt dasselbe.
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("log_dup:oe1aaa;"));
        QVERIFY(warteAuf(QStringLiteral("log_dup_ok:")));
        QVERIFY(zeilenMit(QStringLiteral("log_dup_ok:")).first()
                    .startsWith(QStringLiteral("log_dup_ok:OE1AAA,2,")));

        // Ein nie gearbeitetes Rufzeichen: bekannt als UNBEKANNT, mit 0 —
        // nicht mit Schweigen, das sich wie ein Fehler liest.
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("log_dup:OE9ZZZ;"));
        QVERIFY(warteAuf(QStringLiteral("log_dup_ok:")));
        QVERIFY2(zeilenMit(QStringLiteral("log_dup_ok:")).first()
                     .startsWith(QStringLiteral("log_dup_ok:OE9ZZZ,0,")),
                 qPrintable(zeilenMit(QStringLiteral("log_dup_ok:")).first()));
    }

    /// Kein Rufzeichen, keine Auskunft — und ein verirrter Rahmen wird
    /// nicht als Rufzeichen gesucht.
    void unsinnWirdAbgelehnt()
    {
        TciServer server(nullptr);
        QWebSocket client;
        QVERIFY(aufbauen(server, client, /*loggenFrei=*/true));

        client.sendTextMessage(QStringLiteral("log_dup:;"));
        QVERIFY(warteAuf(QStringLiteral("log_dup_err:")));

        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("log_dup:%1;")
                                   .arg(QString(64, QLatin1Char('X'))));
        QVERIFY(warteAuf(QStringLiteral("log_dup_err:")));
    }

    /// Ein Semikolon im Logbuch beendet die Zeile -- und was danach kommt,
    /// liest die Gegenseite als NEUEN BEFEHL.
    ///
    /// Die Felder dieser Zeilen kommen aus der ADIF-Datei, und darin liegen
    /// auch Einfuhren aus anderen Programmen. Ein Komma verschiebt alle
    /// folgenden Felder (aus dem Rufzeichen wird das Band), ein Semikolon
    /// beendet die Zeile. Gefunden am 2026-10-07 beim Nachlesen der eigenen
    /// Antworten; gesichert in TciFeld::sicher.
    /// ADIF-Import aus der App: erst Vorschau (nichts geschrieben), dann
    /// nach log_import_ok zusammenfuehren -- mit datierter Kopie vorher.
    void adifImportErstVorschauDannSchreiben()
    {
        TciServer server(nullptr);
        QWebSocket client;
        QVERIFY2(aufbauen(server, client, /*loggenFrei=*/true), "Aufbau gescheitert");
        QVERIFY(eintragen(client, {QStringLiteral("OE1AAA"), QStringLiteral("OE2BBB")}));
        const QString pfad = LogbookDatei::pfad();
        QVector<Longpath::LogEntry> datei = Longpath::AdifLog::read(pfad);
        QCOMPARE(datei.size(), 2);
        // Die Importdatei: beide vorhandenen plus ein neuer Kontakt.
        Longpath::LogEntry neu = datei.first();
        neu.call = QStringLiteral("W1XYZ");
        neu.timeOn = neu.timeOn.addDays(-30);
        QVector<Longpath::LogEntry> rein = datei;
        rein << neu;
        const QString tmp = pfad + QStringLiteral(".probe.adi");
        QVERIFY(Longpath::AdifLog::write(tmp, rein));
        QFile f(tmp); QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray b64 = f.readAll().toBase64();
        f.close(); QFile::remove(tmp);
        for (int k = 1; k <= 3; ++k) { QFile::remove(tmp + QStringLiteral(".bak%1").arg(k)); }
        const int drittel = b64.size() / 3 + 1;
        const QByteArray vorher = [&]() { QFile g(pfad); g.open(QIODevice::ReadOnly); return g.readAll(); }();
        m_antworten.clear();
        for (int t = 0; t < 3; ++t) {
            client.sendTextMessage(QStringLiteral("log_import:imp1,%1,3,%2;")
                                       .arg(t).arg(QString::fromLatin1(b64.mid(t * drittel, drittel))));
        }
        QVERIFY(warteAuf(QStringLiteral("log_import_vorschau:")));
        QCOMPARE(zeilenMit(QStringLiteral("log_import_vorschau:")).first(),
                 QStringLiteral("log_import_vorschau:imp1,3,1,2,0;"));
        // Nach der Vorschau ist die Datei unberuehrt.
        { QFile g(pfad); QVERIFY(g.open(QIODevice::ReadOnly)); QCOMPARE(g.readAll(), vorher); }
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("log_import_ok:imp1;"));
        QVERIFY(warteAuf(QStringLiteral("log_import_fertig:")));
        const QString fertig = zeilenMit(QStringLiteral("log_import_fertig:")).first();
        QVERIFY2(fertig.startsWith(QStringLiteral("log_import_fertig:imp1,1,2,0,logbook.adi.")), qPrintable(fertig));
        QCOMPARE(Longpath::AdifLog::read(pfad).size(), 3);
        // Die datierte Kopie haelt den alten Stand.
        const QString kopie = QFileInfo(pfad).dir().filePath(
            QUrl::fromPercentEncoding(fertig.section(QLatin1Char(','), 4).chopped(1).toLatin1()));
        QVERIFY2(QFile::exists(kopie), qPrintable(kopie));
        QCOMPARE(Longpath::AdifLog::read(kopie).size(), 2);
        QFile::remove(kopie);
        // Ein zweites ok ohne neue Datei tut nichts.
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("log_import_ok:imp1;"));
        QVERIFY(warteAuf(QStringLiteral("log_import_err:imp1,")));
        QCOMPARE(Longpath::AdifLog::read(pfad).size(), 3);
    }

    void adifImportGesperrtUndInFalscherReihe()
    {
        {
            TciServer server(nullptr);
            QWebSocket client;
            QVERIFY2(aufbauen(server, client, /*loggenFrei=*/false), "Aufbau gescheitert");
            client.sendTextMessage(QStringLiteral("log_import:x,0,1,PEVPUj4=;"));
            QVERIFY(warteAuf(QStringLiteral("log_import_err:x,not%20allowed")));
            QVERIFY(!QFile::exists(LogbookDatei::pfad()) || Longpath::AdifLog::read(LogbookDatei::pfad()).isEmpty());
        }
        m_antworten.clear();
        TciServer server(nullptr);
        QWebSocket client;
        QVERIFY2(aufbauen(server, client, /*loggenFrei=*/true), "Aufbau gescheitert");
        client.sendTextMessage(QStringLiteral("log_import:y,1,2,AAAA;"));
        QVERIFY(warteAuf(QStringLiteral("log_import_err:y,")));
    }

    /// SOTA-Gipfel aus der App: erst Vorschlaege (nichts geschrieben), dann
    /// nur die angehakten -- am Datensatz wiedergefunden, auch wenn
    /// dazwischen ein neuer Kontakt ins Log kam. Sicherung vorher.
    void sotaGipfelNachtragenAusDerApp()
    {
        TciServer server(nullptr);
        QWebSocket client;
        QVERIFY2(aufbauen(server, client, /*loggenFrei=*/true), "Aufbau gescheitert");
        const QString pfad = LogbookDatei::pfad();
        auto qso = [](const QString& c, int tag, int monat, int h, int m) {
            Longpath::LogEntry e;
            e.call = c; e.band = QStringLiteral("2m"); e.mode = QStringLiteral("SSB");
            e.timeOn = QDateTime(QDate(2026, monat, tag), QTime(h, m), QTimeZone::UTC);
            return e;
        };
        QVERIFY(Longpath::AdifLog::write(pfad, {qso(QStringLiteral("OM2Y"), 4, 7, 19, 8),
                                                qso(QStringLiteral("SN7L"), 4, 7, 19, 26),
                                                qso(QStringLiteral("OE5PEN"), 21, 6, 9, 39)}));
        const QByteArray csv =
            "V2,OE5SOS/P,OE/OO-106,04/07/2026,1908,144MHz,SSB,OM2Y,,\r\n"
            "V2,OE5SOS/P,OE/OO-106,04/07/2026,1926,144MHz,SSB,SN7L,,\r\n"
            "V2,OE5SOS/P,OE/OO-106,21/06/2026,0939,144MHz,FM,OE5PEN,OE/OO-120,\r\n";
        const QByteArray vorher = [&]() { QFile g(pfad); g.open(QIODevice::ReadOnly); return g.readAll(); }();
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("log_sota:s1,0,1,%1;").arg(QString::fromLatin1(csv.toBase64())));
        QVERIFY(warteAuf(QStringLiteral("log_sota_vorschau:s1,")));
        const QString v = zeilenMit(QStringLiteral("log_sota_vorschau:")).first();
        const QStringList zeilen = v.chopped(1).section(QLatin1Char(','), 5).split(QLatin1Char('|'));
        QCOMPARE(zeilen.size(), 3);
        { QFile g(pfad); QVERIFY(g.open(QIODevice::ReadOnly)); QCOMPARE(g.readAll(), vorher); }
        // Welche Zeile ist OE5PEN? (Reihenfolge legt SotaNachtrag fest.)
        int pen = -1, om = -1;
        for (int i = 0; i < zeilen.size(); ++i) {
            if (zeilen.at(i).section(QLatin1Char(':'), 1, 1) == QStringLiteral("OE5PEN")) { pen = i; }
            if (zeilen.at(i).section(QLatin1Char(':'), 1, 1) == QStringLiteral("OM2Y")) { om = i; }
        }
        QVERIFY(pen >= 0 && om >= 0);
        QCOMPARE(QUrl::fromPercentEncoding(zeilen.at(pen).section(QLatin1Char(':'), 5, 5).toLatin1()),
                 QStringLiteral("OE/OO-120"));
        // Dazwischen kommt ein aelterer Kontakt dazu (etwa ein Import) -- er
        // sortiert nach vorne, die Indizes von damals zeigen daneben.
        {
            QVector<Longpath::LogEntry> l = Longpath::AdifLog::read(pfad);
            l.prepend(qso(QStringLiteral("OE1NEU"), 1, 1, 8, 0));
            QVERIFY(Longpath::AdifLog::write(pfad, l));
        }
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("log_sota_ok:s1,%1.%2;").arg(pen).arg(om));
        QVERIFY(warteAuf(QStringLiteral("log_sota_fertig:s1,2,")));
        const QVector<Longpath::LogEntry> nach = Longpath::AdifLog::read(pfad);
        QCOMPARE(nach.size(), 4);
        int gesetzt = 0;
        for (const Longpath::LogEntry& e : nach) {
            if (e.call == QStringLiteral("OE5PEN")) { QCOMPARE(e.mySotaRef, QStringLiteral("OE/OO-106")); QCOMPARE(e.sotaRef, QStringLiteral("OE/OO-120")); ++gesetzt; }
            if (e.call == QStringLiteral("OM2Y")) { QCOMPARE(e.mySotaRef, QStringLiteral("OE/OO-106")); ++gesetzt; }
            if (e.call == QStringLiteral("SN7L") || e.call == QStringLiteral("OE1NEU")) { QVERIFY(e.mySotaRef.isEmpty()); }
        }
        QCOMPARE(gesetzt, 2);
        const QString f = zeilenMit(QStringLiteral("log_sota_fertig:")).first();
        const QString sich = QFileInfo(pfad).dir().filePath(
            QUrl::fromPercentEncoding(f.chopped(1).section(QLatin1Char(','), 2).toLatin1()));
        QVERIFY2(sich.contains(QStringLiteral(".before-sota-")) && QFile::exists(sich), qPrintable(sich));
        QCOMPARE(Longpath::AdifLog::read(sich).size(), 4);
        QFile::remove(sich);
    }

    /// Upload-Warteschlange lesen: je Dienst die wartenden Kontakte.
    void uploadWarteschlangeLesen()
    {
        TciServer server(nullptr);
        QWebSocket client;
        QVERIFY2(aufbauen(server, client, /*loggenFrei=*/true), "Aufbau gescheitert");
        client.sendTextMessage(QStringLiteral("log_upload:;"));
        QVERIFY(warteAuf(QStringLiteral("log_upload_ist:")));
        QCOMPARE(zeilenMit(QStringLiteral("log_upload_ist:")).first(), QStringLiteral("log_upload_ist:0,;"));
        server.setUploadStandQuelle([]() {
            return QVector<QPair<QString, int>>{{QStringLiteral("QRZ"), 2}, {QStringLiteral("Wave log"), 1}};
        });
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("log_upload:;"));
        QVERIFY(warteAuf(QStringLiteral("log_upload_ist:")));
        QCOMPARE(zeilenMit(QStringLiteral("log_upload_ist:")).first(),
                 QStringLiteral("log_upload_ist:3,QRZ:2|Wave%20log:1;"));
    }

    void einSemikolonImLogbuchBleibtEinFeld()
    {
        // Der Datensatz geht an `log_qso:` vorbei direkt in die Datei --
        // genau so, wie eine Einfuhr aus einem anderen Programm es taete.
        QFile f(LogbookDatei::pfad());
        QVERIFY2(f.open(QIODevice::WriteOnly | QIODevice::Text),
                 qPrintable(f.errorString()));
        f.write("Longpath Pruefstand\n<EOH>\n"
                "<CALL:6>OE5SOS<QSO_DATE:8>20261007<TIME_ON:6>041530"
                "<BAND:12>20M;trx:0,true<MODE:3>SSB"
                "<RST_SENT:2>59<RST_RCVD:2>59<EOR>\n");
        f.close();

        TciServer server(nullptr);
        QWebSocket client;
        QVERIFY2(aufbauen(server, client, /*loggenFrei=*/true), "Aufbau gescheitert");

        client.sendTextMessage(QStringLiteral("log_last:1;"));
        QVERIFY2(warteAuf(QStringLiteral("log_last_ok:")), "Keine Abschlusszeile");

        const QStringList zeilen = zeilenMit(QStringLiteral("log_qso_zeile:"));
        QCOMPARE(zeilen.size(), 1);
        const QString z = zeilen.first();

        // DER Punkt: genau ein Semikolon, und das steht am Ende.
        QCOMPARE(z.count(QLatin1Char(';')), 1);
        QVERIFY2(z.endsWith(QLatin1Char(';')), qPrintable(z));
        // Und genau zehn Felder (seit 2026-12-05 mit Freq und Submode) --
        // das Komma aus dem Band hat keines dazugemacht.
        const QStringList ff = z.mid(QStringLiteral("log_qso_zeile:").size())
                                   .chopped(1).split(QLatin1Char(','));
        QCOMPARE(ff.size(), 10);
        QCOMPARE(ff.at(3), QStringLiteral("OE5SOS"));
        // Der Text bleibt sichtbar, nur die Trennzeichen sind weg: im
        // Protokoll soll man sehen, dass etwas Seltsames ankam.
        QVERIFY2(ff.at(4).contains(QStringLiteral("20M")), qPrintable(ff.at(4)));
        QVERIFY2(!ff.at(4).contains(QLatin1Char(';')), qPrintable(ff.at(4)));
        QVERIFY2(!ff.at(4).contains(QLatin1Char(',')), qPrintable(ff.at(4)));
    }
};

QTEST_MAIN(TestTciLogbuchLesen)
#include "tst_tci_logbuch_lesen.moc"

#else   // HAVE_WEBSOCKETS

#include <QtTest>
class TestTciLogbuchLesen : public QObject { Q_OBJECT };
QTEST_MAIN(TestTciLogbuchLesen)
#include "tst_tci_logbuch_lesen.moc"

#endif
