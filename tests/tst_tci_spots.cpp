// Prüfstand: die Spots, die das Telefon bekommt — und die, die es nicht
// bekommen darf.
//
// Longpath-eigener TCI-Befehl (2026-10-05):
//
//     spots:<rx>;  -> spot_zeile:<nr>,<hz>,<ruf>,<mode>,<quelle>,<alter>,<farbe>,<db>,<kommentar>,<spotter>,<an mich>,<dt>;
//                     spots_ok:<anzahl>;
//                  oder spots_err:<grund>;
//
// Die Auswahl selbst steht in `tst_spot_auswahl` — hier geht es um den Weg
// durch den Server, und der hat eigene Zusagen:
//
//   * Ohne Anmeldung kommt gar nichts. Spots sind zwar öffentliche
//     Clustermeldungen, aber die Steuerleitung ist es nicht.
//   * Die Anzahl in der Abschlusszeile stimmt mit den gesendeten Zeilen
//     überein — dieselbe Zusage wie bei `log_last:`, aus demselben Grund:
//     eine kürzere Liste sieht aus wie ein leereres Band.
//   * Ein fehlender Empfänger wird als FEHLER gemeldet, nicht als leere
//     Liste. "Ich kann gerade nicht" und "da ist nichts" sind zwei
//     verschiedene Auskünfte, und nur eine davon heißt: weiterdrehen.
//
// Ohne abonniertes Spektrum kennt der Server die Spanne nicht; dann gilt
// die Vorgabe von 48 kHz (SpotAuswahl::kSpanneVorgabeHz). Genau darauf
// sind die Frequenzen hier gerechnet.

#ifdef HAVE_WEBSOCKETS

#include "core/WsprDecoder.h"
#include "core/SpotCollectorClient.h"
#include "core/strip/StripChain.h"
#include <algorithm>
#include <QtTest>
#include <QImage>
#include <QDateTime>
#include <QTimeZone>
#include <QColor>
#include <QSignalSpy>
#include <QWebSocket>
#include <QTemporaryDir>
#include "core/MicProfileManager.h"
#include "models/TransmitModel.h"
#include "models/NotchModel.h"
#include "core/Bakenmonitor.h"
#include "models/bandstack/BandStackController.h"
#include "core/safety/SwrProtectionController.h"
#include <QFile>

#include "core/AppSettings.h"
#include "core/DxSpot.h"
#include "models/SpotTableModel.h"
#include "core/TciServer.h"
#include "core/SettingsBackup.h"
#include <QUrl>
#include <QFileInfo>
#include "gui/applets/Ft8PlatzStand.h"
#include "core/StepAttenuatorController.h"
#include "core/LocatorJagd.h"
#include "models/RadioModel.h"
#include "models/SliceModel.h"
#include "models/SpotModel.h"
#include "TciBurstHelfer.h"

using namespace Longpath;

namespace {
constexpr char kToken[] = "PRUEFTOKEN1234";
constexpr double kMitteHz = 14'100'000.0;
}

class TestTciSpots : public QObject {
    Q_OBJECT

private:
    QStringList m_antworten;

    bool aufbauen(TciServer& server, QWebSocket& client, bool anmelden = true)
    {
        if (!TciServer::setRemoteToken(QString::fromLatin1(kToken))) { return false; }
        if (!server.start(0)) { return false; }
        server.setTreatAllClientsAsRemoteForTest(true);

        connect(&client, &QWebSocket::textMessageReceived, this,
                [this](const QString& m) {
                    if (m.startsWith(QStringLiteral("spot")) || m.startsWith(QStringLiteral("tx_fuss")) || m.startsWith(QStringLiteral("rx_fuss")) || m.startsWith(QStringLiteral("notch_")) || m.startsWith(QStringLiteral("bs_")) || m.startsWith(QStringLiteral("rx_eq")) || m.startsWith(QStringLiteral("tx_eq")) || m.startsWith(QStringLiteral("baken_")) || m.startsWith(QStringLiteral("dekoder_")) || m.startsWith(QStringLiteral("ft8_fund")) || m.startsWith(QStringLiteral("ft8_platz")) || m.startsWith(QStringLiteral("ft8_plaetze")) || m.startsWith(QStringLiteral("support_bundle")) || m.startsWith(QStringLiteral("audio_chain")) || m.startsWith(QStringLiteral("tx_audio_check")) || m.startsWith(QStringLiteral("zero_beat")) || m.startsWith(QStringLiteral("ft8_wartend")) || m.startsWith(QStringLiteral("wspr_")) || m.startsWith(QStringLiteral("aprs_rahmen")) || m.startsWith(QStringLiteral("sstv_bild")) || m.startsWith(QStringLiteral("spot_quelle")) || m.startsWith(QStringLiteral("ft8_status")) || m.startsWith(QStringLiteral("log_worked")) || m.startsWith(QStringLiteral("rotor_ziele")) || m.startsWith(QStringLiteral("log_qrz")) || m.startsWith(QStringLiteral("station_ist")) || m.startsWith(QStringLiteral("asr_ist")) || m.startsWith(QStringLiteral("strip_profil_ist")) || m.startsWith(QStringLiteral("strip_stufen_ist")) || m.startsWith(QStringLiteral("pa_sensors")) || m.startsWith(QStringLiteral("einst_sicherung")) || m.startsWith(QStringLiteral("ft8_also")) || m.startsWith(QStringLiteral("cpu_ist")) || m.startsWith(QStringLiteral("warn_ist"))) { m_antworten << m; }
                });

        QSignalSpy verbunden(&client, &QWebSocket::connected);
        client.open(QUrl(QStringLiteral("ws://127.0.0.1:%1").arg(server.port())));
        if (!verbunden.wait(2000)) { return false; }
        if (!anmelden) { return true; }

        client.sendTextMessage(QStringLiteral("auth:%1;").arg(QLatin1String(kToken)));
        return TciTest::warteAufReady(client);
    }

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

    static void spotten(SpotModel* m, int index, const QString& ruf, double mhz,
                        const QString& quelle = QStringLiteral("CLUSTER"))
    {
        QMap<QString, QString> kvs;
        kvs.insert(QStringLiteral("callsign"), ruf);
        kvs.insert(QStringLiteral("rx_freq"), QString::number(mhz, 'f', 6));
        kvs.insert(QStringLiteral("mode"), QStringLiteral("CW"));
        kvs.insert(QStringLiteral("source"), quelle);
        kvs.insert(QStringLiteral("lifetime_seconds"), QStringLiteral("1800"));
        m->applySpotStatus(index, kvs);
    }

private slots:

    void init() { m_antworten.clear(); }
    void cleanup() { TciServer::setRemoteToken(QString()); }

    /// Der Normalfall: was im Bild liegt, kommt — nach Frequenz, mit
    /// stimmender Anzahl.
    void nurDieSpotsImBild()
    {
        RadioModel model;
        model.addSlice();
        QVERIFY(model.activeSlice());
        model.activeSlice()->setFrequency(kMitteHz);

        SpotModel* sm = model.spotModel();
        QVERIFY(sm);
        spotten(sm, 1, QStringLiteral("OE1DX"), 14.110);
        spotten(sm, 2, QStringLiteral("OE2DX"), 14.090);
        spotten(sm, 3, QStringLiteral("WEIT"),   7.030);   // anderes Band
        spotten(sm, 4, QStringLiteral("FERN"),  14.200);   // zu weit

        TciServer server(&model);
        QWebSocket client;
        QVERIFY2(aufbauen(server, client), "Aufbau gescheitert");

        client.sendTextMessage(QStringLiteral("spots:0;"));
        QVERIFY2(warteAuf(QStringLiteral("spots_ok:")), "Keine Abschlusszeile");

        const QStringList z = zeilenMit(QStringLiteral("spot_zeile:"));
        QCOMPARE(z.size(), 2);
        QCOMPARE(zeilenMit(QStringLiteral("spots_ok:")).first(),
                 QStringLiteral("spots_ok:2;"));

        // Nach Frequenz, und die Nummern beginnen bei 0.
        QVERIFY2(z.at(0).startsWith(QStringLiteral("spot_zeile:0,14090000,OE2DX,CW,CLUSTER,")),
                 qPrintable(z.at(0)));
        QVERIFY2(z.at(1).startsWith(QStringLiteral("spot_zeile:1,14110000,OE1DX,CW,CLUSTER,")),
                 qPrintable(z.at(1)));

        // Sieben Felder, wie die Seite sie liest; das siebte ist die Farbe
        // im Panadapter -- ein Cluster-Spot ohne DXCC-Befund und ohne
        // Override ist Cyan wie in SpectrumWidget::drawSpotMarkers.
        const QStringList f = z.at(0).mid(QStringLiteral("spot_zeile:").size())
                                  .chopped(1).split(QLatin1Char(','));
        QCOMPARE(f.size(), 15);
        QCOMPARE(f.at(6), QStringLiteral("#00b4d8"));
        // dB und Kommentar (2026-12-05): ein Cluster-Spot ohne Messung hat
        // ein LEERES dB-Feld, keine erfundene Null.
        QVERIFY2(f.at(7).isEmpty(), qPrintable(f.at(7)));
        // Ebenso DT: niemand hat ihn gemessen.
        QVERIFY2(f.at(11).isEmpty(), qPrintable(f.at(11)));
    }

    /// Ein eigener FT8-Fund bringt dB und Nachricht mit, wie das Ft8Applet
    /// sie zeigt -- und ein Komma im Kommentar zerlegt die Zeile nicht.
    void eigenerFundBringtDbUndNachricht()
    {
        RadioModel model;
        model.addSlice();
        model.activeSlice()->setFrequency(kMitteHz);
        SpotModel* sm = model.spotModel();
        QVERIFY(sm);
        QMap<QString, QString> kvs;
        kvs.insert(QStringLiteral("callsign"), QStringLiteral("JA1QRS"));
        kvs.insert(QStringLiteral("rx_freq"), QStringLiteral("14.101235"));
        kvs.insert(QStringLiteral("mode"), QStringLiteral("FT8"));
        kvs.insert(QStringLiteral("source"), QStringLiteral("Longpath"));
        kvs.insert(QStringLiteral("snr"), QStringLiteral("-12"));
        kvs.insert(QStringLiteral("dt"), QStringLiteral("-0.4"));
        kvs.insert(QStringLiteral("comment"), QStringLiteral("FT8  CQ JA1QRS PM95, test"));
        kvs.insert(QStringLiteral("spotter_callsign"), QStringLiteral("Longpath"));
        kvs.insert(QStringLiteral("lifetime_seconds"), QStringLiteral("120"));
        sm->applySpotStatus(7, kvs);

        TciServer server(&model);
        QWebSocket client;
        QVERIFY(aufbauen(server, client));
        client.sendTextMessage(QStringLiteral("spots:0;"));
        QVERIFY2(warteAuf(QStringLiteral("spots_ok:")), "Keine Abschlusszeile");
        const QStringList z = zeilenMit(QStringLiteral("spot_zeile:"));
        QCOMPARE(z.size(), 1);
        const QStringList f = z.at(0).mid(QStringLiteral("spot_zeile:").size())
                                  .chopped(1).split(QLatin1Char(','));
        QCOMPARE(f.size(), 15);
        QCOMPARE(f.at(2), QStringLiteral("JA1QRS"));
        QCOMPARE(f.at(7), QStringLiteral("-12"));
        QCOMPARE(f.at(8), QStringLiteral("FT8 CQ JA1QRS PM95 test"));
        QCOMPARE(f.at(9), QStringLiteral("Longpath"));
        QCOMPARE(f.at(10), QStringLiteral("0"));   // CQ, nicht an mich
        QCOMPARE(f.at(11), QStringLiteral("-0.4")); // DT wie im Ft8Applet
    }

    /// Felder 13 und 14 (2026-12-08): neues Grossfeld wie Ft8Applet
    /// (Locator der Nachricht, nicht im Logbuch) und der eigene Sendeton.
    /// Ohne Logbuch ist nichts neu -- "unbekannt" ist kein Fund.
    // tx_fuss: (2026-12-08): die Fusszeile des TX-Reiters fuer die App --
    // Mikrofonquelle, Profilname und filterDisplayText wie TxApplet.
    // FT8-Funde wie die Fundliste am Mac (2026-12-08): jede Dekodierung
    // eine Zeile; erst der Vorrat bei der Anmeldung, dann jede neue; ohne
    // Anmeldung nichts.
    // WSPR-Funde fuer die App (2026-12-13): Status, Vorrat, je Fenster die
    // Funde und eine wspr_slot:-Zeile (auch leer); abbestellt nichts mehr.
    // Spot-Quellen wie die Reiter des Spot Hub (2026-12-13): Liste, Start
    // und Stop mit den gespeicherten Werten. SpotCollector bindet nur UDP.
    void spotQuellenWieDerSpotHub()
    {
        RadioModel model;
        TciServer server(&model);
        QWebSocket client;
        QVERIFY(aufbauen(server, client));
        AppSettings::instance().setValue(QStringLiteral("SpotCollectorPort"), 39971);
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("spot_quellen:;"));
        QVERIFY(warteAuf(QStringLiteral("spot_quellen_ok:")));
        const QStringList z = zeilenMit(QStringLiteral("spot_quelle:"));
        QVERIFY(z.contains(QStringLiteral("spot_quelle:spotcollector,0,UDP%2039971;")));
        QVERIFY(z.contains(QStringLiteral("spot_quelle:cluster,0,dxc.nc7j.com%3A7300;")));
        QCOMPARE(z.size(), 8);
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("spot_quelle:spotcollector,1;"));
        QVERIFY(warteAuf(QStringLiteral("spot_quellen_ok:"), 4000));
        QVERIFY(zeilenMit(QStringLiteral("spot_quelle:")).contains(QStringLiteral("spot_quelle:spotcollector,1,UDP%2039971;")));
        QVERIFY(model.spotCollector()->isListening());
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("spot_quelle:spotcollector,0;"));
        QVERIFY(warteAuf(QStringLiteral("spot_quellen_ok:"), 4000));
        QVERIFY(!model.spotCollector()->isListening());
        AppSettings::instance().setValue(QStringLiteral("SpotCollectorPort"), QVariant());
    }

    void wsprFundWieDasApplet()
    {
        RadioModel model;
        TciServer server(&model);
        QWebSocket client;
        QVERIFY(aufbauen(server, client));
        const QDateTime start(QDate(2026, 12, 13), QTime(8, 56, 0), QTimeZone::UTC);
        WsprSpot s;
        s.snrDb = -15.4f; s.dtSec = 0.24f; s.freqMhz = 14.097079; s.driftHz = -1;
        s.call = QStringLiteral("G7GGK"); s.locator = QStringLiteral("IO80"); s.powerDbm = 23;
        WsprSpot t = s; t.call = QStringLiteral("<PJ4/K1ABC>"); t.locator.clear(); t.powerDbm = -1;
        server.meldeWsprStatus(QStringLiteral("08:56 UTC: 2 heard"));
        server.meldeWsprFenster(start, { s, t });
        QCOMPARE(server.wsprFundVorrat(), 3);
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("wspr_fund:1;"));
        QVERIFY(warteAuf(QStringLiteral("wspr_slot:")));
        const qint64 e = start.toSecsSinceEpoch();
        QCOMPARE(zeilenMit(QStringLiteral("wspr_status:")).value(0), QStringLiteral("wspr_status:08%3A56%20UTC%3A%202%20heard;"));
        QCOMPARE(zeilenMit(QStringLiteral("wspr_fund:")),
                 QStringList({ QStringLiteral("wspr_fund:%1,-15,0.2,14.097079,-1,G7GGK,IO80,23;").arg(e),
                               QStringLiteral("wspr_fund:%1,-15,0.2,14.097079,-1,%3CPJ4%2FK1ABC%3E,,-;").arg(e) }));
        QCOMPARE(zeilenMit(QStringLiteral("wspr_slot:")).value(0), QStringLiteral("wspr_slot:%1,2;").arg(e));
        m_antworten.clear();
        server.meldeWsprFenster(start.addSecs(120), {});
        QVERIFY(warteAuf(QStringLiteral("wspr_slot:")));
        QCOMPARE(zeilenMit(QStringLiteral("wspr_slot:")).value(0), QStringLiteral("wspr_slot:%1,0;").arg(e + 120));
        client.sendTextMessage(QStringLiteral("wspr_fund:0;"));
        QTest::qWait(100);
        m_antworten.clear();
        server.meldeWsprFenster(start.addSecs(240), { s });
        QTest::qWait(200);
        QVERIFY(zeilenMit(QStringLiteral("wspr_")).isEmpty());
        for (int i = 0; i < TciServer::kWsprFundVorrat; ++i) { server.meldeWsprFenster(start, { s }); }
        QCOMPARE(server.wsprFundVorrat(), TciServer::kWsprFundVorrat);
    }

    void supportBuendel()
    {
        RadioModel model;
        TciServer server(&model);
        QWebSocket client;
        QVERIFY(aufbauen(server, client));
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("support_bundle:;"));
        QVERIFY(warteAuf(QStringLiteral("support_bundle_ok:")));
        const QString z = zeilenMit(QStringLiteral("support_bundle_ok:")).value(0);
        const QStringList f = z.mid(18).chopped(1).split(QLatin1Char(','));
        QCOMPARE(f.size(), 2);
        const QString datei = QUrl::fromPercentEncoding(f[0].toLatin1());
        const QString ordner = QUrl::fromPercentEncoding(f[1].toLatin1());
        QVERIFY2(datei.startsWith(QStringLiteral("support-bundle-")), qPrintable(datei));
        QVERIFY(QFileInfo::exists(ordner + QLatin1Char('/') + datei));
        QFile::remove(ordner + QLatin1Char('/') + datei);
        // Gleich noch einmal: abgewiesen, kein zweites Paket.
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("support_bundle:;"));
        QVERIFY(warteAuf(QStringLiteral("support_bundle_err:")));
    }

    // Audio Chain und Zero beat (2026-12-13): ohne Geraet kein Sendekanal,
    // und Zero beat sagt ohne Empfaenger sofort warum.
    void audioChainUndZeroBeat()
    {
        RadioModel model;
        TciServer server(&model);
        QWebSocket client;
        QVERIFY(aufbauen(server, client));
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("audio_chain:;"));
        QVERIFY(warteAuf(QStringLiteral("audio_chain_ist:")));
        QCOMPARE(zeilenMit(QStringLiteral("audio_chain_ist:")).value(0),
                 QStringLiteral("audio_chain_ist:0,,,,,,,;"));
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("tx_audio_check:1;"));
        QVERIFY(warteAuf(QStringLiteral("tx_audio_check_ist:")));
        QCOMPARE(zeilenMit(QStringLiteral("tx_audio_check_ist:")).value(0),
                 QStringLiteral("tx_audio_check_ist:0,no%20radio%20connected;"));
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("zero_beat:7;"));
        QVERIFY(warteAuf(QStringLiteral("zero_beat_err:")));
        QVERIFY(zeilenMit(QStringLiteral("zero_beat_err:")).value(0)
                    .startsWith(QStringLiteral("zero_beat_err:7,")));
    }

    void ft8PlaetzeNurLesen()
    {
        RadioModel model;
        TciServer server(&model);
        QWebSocket client;
        QVERIFY(aufbauen(server, client));
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("ft8_plaetze:1;"));
        QVERIFY(warteAuf(QStringLiteral("ft8_plaetze_ok:1,0;")));
        QCOMPARE(zeilenMit(QStringLiteral("ft8_platz:")).size(), 0);
        Ft8PlaetzeStand st;
        st.plaetzeGesamt = 3;
        st.sendet = true;
        Ft8PlatzStand p;
        p.partner = QStringLiteral("F5PZT"); p.land = QStringLiteral("France");
        p.tonHz = 1234; p.zug = QStringLiteral("R-12, ok"); p.gesendet = -7; p.empfangen = -12; p.stufe = 3;
        st.plaetze << p << Ft8PlatzStand{};
        st.wartende << Ft8WartenderStand{QStringLiteral("OE3TVJ"), QStringLiteral("Austria"), -5};
        m_antworten.clear();
        server.meldeFt8Plaetze(st);
        QVERIFY(warteAuf(QStringLiteral("ft8_plaetze_ok:3,1;")));
        QCOMPARE(zeilenMit(QStringLiteral("ft8_platz:0,")).value(0),
                 QStringLiteral("ft8_platz:0,F5PZT,France,1234,R-12%2C%20ok,-7,-12,3;"));
        QCOMPARE(zeilenMit(QStringLiteral("ft8_platz:1,")).value(0),
                 QStringLiteral("ft8_platz:1,,,0,,-99,-99,0;"));
        QCOMPARE(zeilenMit(QStringLiteral("ft8_wartend:")).value(0),
                 QStringLiteral("ft8_wartend:OE3TVJ,Austria,-5;"));
    }

    void pskAprsSstvWieDieApplets()
    {
        RadioModel model;
        TciServer server(&model);
        QWebSocket client;
        QVERIFY(aufbauen(server, client));
        server.meldeDekoderText(QStringLiteral("psk"), QStringLiteral("CQ CQ de OE5SOS, k;"));
        server.meldeDekoderStatus(QStringLiteral("psk"), QStringLiteral("Signal at 1000 Hz"));
        server.meldeDekoderStatus(QStringLiteral("aprs"), QStringLiteral("Frames: 1 good, 0 bad CRC"));
        server.meldeAprsRahmen(QStringLiteral("10:11:12"), QStringLiteral("OE5XYZ-9"), QStringLiteral("APRS"),
                               QStringLiteral("WIDE1-1,WIDE2-1"), QStringLiteral("47.9000N 13.8000E  hi, there;"));
        QImage bild(320, 256, QImage::Format_RGB32);
        bild.fill(Qt::darkGreen);
        server.meldeSstvBild(bild, QStringLiteral("Martin M1"), true);
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("dekoder:1;"));
        QVERIFY(warteAuf(QStringLiteral("sstv_bild:")));
        QVERIFY(zeilenMit(QStringLiteral("dekoder_vorrat:psk,")).value(0)
                    == QStringLiteral("dekoder_vorrat:psk,CQ%20CQ%20de%20OE5SOS%2C%20k%3B;"));
        QCOMPARE(zeilenMit(QStringLiteral("dekoder_status:psk,")).value(0),
                 QStringLiteral("dekoder_status:psk,Signal%20at%201000%20Hz;"));
        QCOMPARE(zeilenMit(QStringLiteral("dekoder_status:aprs,")).size(), 1);
        QCOMPARE(zeilenMit(QStringLiteral("aprs_rahmen:")).value(0),
                 QStringLiteral("aprs_rahmen:10%3A11%3A12,OE5XYZ-9,APRS,WIDE1-1%2CWIDE2-1,47.9000N%2013.8000E%20%20hi%2C%20there%3B;"));
        const QString s = zeilenMit(QStringLiteral("sstv_bild:")).value(0);
        QVERIFY(s.startsWith(QStringLiteral("sstv_bild:Martin%20M1,1,")));
        const QByteArray jpeg = QByteArray::fromBase64(s.mid(s.indexOf(QStringLiteral(",1,")) + 3).chopped(1).toLatin1());
        QImage zurueck;
        QVERIFY(zurueck.loadFromData(jpeg, "JPEG"));
        QCOMPARE(zurueck.size(), QSize(320, 256));
        // Laufend und gedeckelt.
        m_antworten.clear();
        server.meldeDekoderText(QStringLiteral("psk"), QStringLiteral("73"));
        QVERIFY(warteAuf(QStringLiteral("dekoder_text:psk,73;")));
        for (int i = 0; i < TciServer::kSstvVorrat + 3; ++i) { server.meldeSstvBild(bild, QStringLiteral("PD90"), false); }
        for (int i = 0; i < TciServer::kAprsVorrat + 3; ++i) {
            server.meldeAprsRahmen(QString(), QString(), QString(), QString(), QString());
        }
        client.sendTextMessage(QStringLiteral("dekoder:0;"));
        QTest::qWait(200);
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("dekoder:1;"));
        QTRY_COMPARE_WITH_TIMEOUT(zeilenMit(QStringLiteral("sstv_bild:")).size(), TciServer::kSstvVorrat, 4000);
        QCOMPARE(zeilenMit(QStringLiteral("aprs_rahmen:")).size(), TciServer::kAprsVorrat);
    }

    void ft8FundWieDieFundliste()
    {
        RadioModel model;
        TciServer server(&model);
        QWebSocket client;
        QVERIFY(aufbauen(server, client));
        Ft8Gehoert g;
        g.rufzeichen = QStringLiteral("JA1QRS");
        g.locator = QStringLiteral("PM95");
        g.snrDb = -21; g.dtSek = 1.26; g.tonHz = 1235; g.freqMHz = 14.075 + 1235 / 1.0e6;
        g.modus = QStringLiteral("FT8");
        g.zeit = QDateTime(QDate(2026, 12, 8), QTime(12, 35, 0), QTimeZone::UTC);
        g.nachricht = QStringLiteral("CQ JA1QRS PM95");
        g.land = QStringLiteral("Japan, Honshu");   // Komma muss heraus
        g.neuesLand = true;
        server.meldeFt8Fund(g);                       // vor der Anmeldung: Vorrat
        QCOMPARE(server.ft8FundVorrat(), 1);
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("ft8_fund:1;"));
        QVERIFY(warteAuf(QStringLiteral("ft8_fund:")));
        QCOMPARE(zeilenMit(QStringLiteral("ft8_fund:")).first(),
                 QStringLiteral("ft8_fund:%1,FT8,-21,1.3,1235,14.076235,1,Japan Honshu,PM95,0,0,JA1QRS,CQ JA1QRS PM95;")
                     .arg(g.zeit.toSecsSinceEpoch()));
        // Zweite Dekodierung derselben Station: eigene Zeile, kein Ersatz.
        // An mich wie spot_zeile Feld 11.
        AppSettings::instance().setValue(QStringLiteral("StationCallsign"), QStringLiteral("OE5SOS"));
        g.nachricht = QStringLiteral("OE5SOS JA1QRS -10"); g.neuesLand = false;
        m_antworten.clear();
        server.meldeFt8Fund(g);
        QVERIFY(warteAuf(QStringLiteral("ft8_fund:")));
        QVERIFY(zeilenMit(QStringLiteral("ft8_fund:")).first().endsWith(QStringLiteral(",0,Japan Honshu,PM95,1,0,JA1QRS,OE5SOS JA1QRS -10;")));
        AppSettings::instance().setValue(QStringLiteral("StationCallsign"), QString());
        // Abbestellt: nichts mehr.
        client.sendTextMessage(QStringLiteral("ft8_fund:0;"));
        QTest::qWait(100);
        m_antworten.clear();
        server.meldeFt8Fund(g);
        QTest::qWait(200);
        QVERIFY(zeilenMit(QStringLiteral("ft8_fund:")).isEmpty());
        // Vorrat gedeckelt.
        for (int i = 0; i < TciServer::kFt8FundVorrat + 10; ++i) { server.meldeFt8Fund(g); }
        QCOMPARE(server.ft8FundVorrat(), TciServer::kFt8FundVorrat);
        TciServer::setRemoteToken(QString());
    }

    // „Also" (2026-12-15): Stand aus der Quelle, Wahl geht als Signal
    // hinaus, Funde der weiteren Baender als ft8_also_fund mit Platz.
    void ft8AlsoWieDasApplet()
    {
        RadioModel model;
        TciServer server(&model);
        QWebSocket client;
        QVERIFY(aufbauen(server, client));
        QString stand = QStringLiteral("1,1,0,0,0,28074000|7074000");
        server.setFt8AlsoQuelle([&stand]() { return stand; });
        QList<QPair<int, double>> gewuenscht;
        connect(&server, &TciServer::ft8AlsoGewuenscht, this,
                [&gewuenscht](int p, double hz) { gewuenscht.append({p, hz}); });
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("ft8_also:;"));
        QVERIFY(warteAuf(QStringLiteral("ft8_also_ist:")));
        QCOMPARE(zeilenMit(QStringLiteral("ft8_also_ist:")).first(),
                 QStringLiteral("ft8_also_ist:1,1,0,0,0,28074000|7074000;"));
        QVERIFY(gewuenscht.isEmpty());
        // Wahl: Signal, dann der Stand.
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("ft8_also:0,28074000;"));
        QVERIFY(warteAuf(QStringLiteral("ft8_also_ist:")));
        QCOMPARE(gewuenscht.size(), 1);
        QCOMPARE(gewuenscht.first().first, 0);
        QCOMPARE(gewuenscht.first().second, 28074000.0);
        // Unsinn geht nicht hinaus.
        client.sendTextMessage(QStringLiteral("ft8_also:5,28074000;"));
        client.sendTextMessage(QStringLiteral("ft8_also:0,-1;"));
        QTest::qWait(200);
        QCOMPARE(gewuenscht.size(), 1);
        // Funde nur an Abonnenten von ft8_fund, mit dem Platz vorn.
        Ft8Gehoert g;
        g.rufzeichen = QStringLiteral("VK2AB");
        g.locator = QStringLiteral("QF56");
        g.snrDb = -12; g.dtSek = 0.4; g.tonHz = 900; g.freqMHz = 28.074900;
        g.modus = QStringLiteral("FT8");
        g.zeit = QDateTime(QDate(2026, 12, 15), QTime(10, 0, 0), QTimeZone::UTC);
        g.nachricht = QStringLiteral("CQ VK2AB QF56");
        g.land = QStringLiteral("Australia");
        m_antworten.clear();
        server.meldeFt8AlsoFund(0, g);
        QTest::qWait(200);
        QVERIFY(zeilenMit(QStringLiteral("ft8_also_fund:")).isEmpty());
        client.sendTextMessage(QStringLiteral("ft8_fund:1;"));
        QTest::qWait(100);
        server.meldeFt8AlsoFund(0, g);
        QVERIFY(warteAuf(QStringLiteral("ft8_also_fund:")));
        QCOMPARE(zeilenMit(QStringLiteral("ft8_also_fund:")).first(),
                 QStringLiteral("ft8_also_fund:0,%1,FT8,-12,0.4,900,28.074900,0,Australia,QF56,0,0,VK2AB,CQ VK2AB QF56;")
                     .arg(g.zeit.toSecsSinceEpoch()));
        // Ein Also-Fund ist kein Fund des Hauptbands.
        QCOMPARE(server.ft8FundVorrat(), 0);
        // Ein geaenderter Stand geht an die Abonnenten.
        stand = QStringLiteral("1,1,28074000,0,0,7074000");
        m_antworten.clear();
        server.meldeFt8AlsoStand();
        QVERIFY(warteAuf(QStringLiteral("ft8_also_ist:")));
        QCOMPARE(zeilenMit(QStringLiteral("ft8_also_ist:")).first(),
                 QStringLiteral("ft8_also_ist:1,1,28074000,0,0,7074000;"));
        TciServer::setRemoteToken(QString());
    }

    // FT8-Statuszeile (2026-12-08): ohne Quelle leer, mit Quelle ihr Text,
    // Kommas und Semikolons heraus.
    void ft8StatusWieDerKopf()
    {
        RadioModel model;
        TciServer server(&model);
        QWebSocket client;
        QVERIFY(aufbauen(server, client));
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("ft8_status:;"));
        QVERIFY(warteAuf(QStringLiteral("ft8_status_ist:")));
        QCOMPARE(zeilenMit(QStringLiteral("ft8_status_ist:")).first(), QStringLiteral("ft8_status_ist:,1,%1;").arg(AppSettings::instance().value(QStringLiteral("Ft8/Durchgaenge"), QStringLiteral("2")).toInt()));
        server.setFt8StatusQuelle([]() { return QStringLiteral("h\u00f6rt, 12; Funde"); });
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("ft8_status:;"));
        QVERIFY(warteAuf(QStringLiteral("ft8_status_ist:")));
        QCOMPARE(zeilenMit(QStringLiteral("ft8_status_ist:")).first(), QStringLiteral("ft8_status_ist:h\u00f6rt 12 Funde,1,%1;").arg(AppSettings::instance().value(QStringLiteral("Ft8/Durchgaenge"), QStringLiteral("2")).toInt()));
        AppSettings::instance().setValue(QStringLiteral("Ft8/Wasserfall"), QStringLiteral("False"));
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("ft8_status:;"));
        QVERIFY(warteAuf(QStringLiteral("ft8_status_ist:")));
        QCOMPARE(zeilenMit(QStringLiteral("ft8_status_ist:")).first(), QStringLiteral("ft8_status_ist:h\u00f6rt 12 Funde,0,%1;").arg(AppSettings::instance().value(QStringLiteral("Ft8/Durchgaenge"), QStringLiteral("2")).toInt()));
        AppSettings::instance().setValue(QStringLiteral("Ft8/Wasserfall"), QStringLiteral("True"));
        // „Passes" setzen: ohne Ziel die Einstellung, mit Ziel das Ziel; 9 -> 3.
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("ft8_durchgaenge:1;"));
        QVERIFY(warteAuf(QStringLiteral("ft8_status_ist:")));
        QVERIFY(zeilenMit(QStringLiteral("ft8_status_ist:")).first().endsWith(QStringLiteral(",1,1;")));
        int gesetzt = 0;
        server.setFt8DurchgaengeZiel([&gesetzt](int n) {
            gesetzt = n;
            AppSettings::instance().setValue(QStringLiteral("Ft8/Durchgaenge"), QString::number(n));
        });
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("ft8_durchgaenge:9;"));
        QVERIFY(warteAuf(QStringLiteral("ft8_status_ist:")));
        QCOMPARE(gesetzt, 3);
        QVERIFY(zeilenMit(QStringLiteral("ft8_status_ist:")).first().endsWith(QStringLiteral(",1,3;")));
        AppSettings::instance().setValue(QStringLiteral("Ft8/Durchgaenge"), QStringLiteral("2"));
        TciServer::setRemoteToken(QString());
    }

    void workedWieDiePanelZeile()
    {
        RadioModel model;
        TciServer server(&model);
        QWebSocket client;
        QVERIFY(aufbauen(server, client));
        // Ohne Quelle: kein Logbuch.
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("log_worked:JA1ABC;"));
        QVERIFY(warteAuf(QStringLiteral("log_worked_err:")));
        QCOMPARE(zeilenMit(QStringLiteral("log_worked_err:")).first(), QStringLiteral("log_worked_err:kein logbuch;"));
        QString gefragt;
        server.setWorkedQuelle([&gefragt](const QString& ruf) {
            gefragt = ruf;
            WorkedSummary w;
            w.entity = QStringLiteral("Japan, Honshu");
            w.knownEntity = true; w.newEntity = false; w.newBand = true; w.newMode = false;
            w.timesWorked = 3;
            w.lastWorked = QDateTime(QDate(2026, 11, 30), QTime(12, 0), QTimeZone::UTC);
            return std::make_pair(w, QStringLiteral("\U0001F1EF\U0001F1F5"));
        });
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("log_worked:ja1abc;"));
        QVERIFY(warteAuf(QStringLiteral("log_worked_ist:")));
        QCOMPARE(gefragt, QStringLiteral("JA1ABC"));
        // Das Komma im Land ist kein Trennzeichen.
        QCOMPARE(zeilenMit(QStringLiteral("log_worked_ist:")).first(),
                 QStringLiteral("log_worked_ist:JA1ABC,1,0,1,0,3,2026-11-30,Japan Honshu,\U0001F1EF\U0001F1F5;"));
        TciServer::setRemoteToken(QString());
    }

    void qrzZeileAusDemCache()
    {
        RadioModel model;
        TciServer server(&model);
        QWebSocket client;
        QVERIFY(aufbauen(server, client));
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("log_qrz:DL1ABC;"));
        QVERIFY(warteAuf(QStringLiteral("log_qrz_err:")));
        QCOMPARE(zeilenMit(QStringLiteral("log_qrz_err:")).first(), QStringLiteral("log_qrz_err:kein logbuch;"));
        server.setQrzQuelle([](const QString& ruf) {
            return ruf == QStringLiteral("DL1ABC")
                ? std::make_pair(QStringLiteral("Hans Muster, jun. · Germany · 512 km"), QStringLiteral("JO62"))
                : std::pair<QString, QString>{};
        });
        server.setQrzFotoQuelle([](const QString& ruf) {
            if (ruf == QStringLiteral("DL1ABC")) { return QStringLiteral("https://cdn-xml.qrz.com/c/dl1abc/foto.jpg"); }
            if (ruf == QStringLiteral("OE1BAD")) { return QStringLiteral("http://example.org/a,b.jpg"); }
            return QString();
        });
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("log_qrz:dl1abc;"));
        client.sendTextMessage(QStringLiteral("log_qrz:OE1BAD;"));
        client.sendTextMessage(QStringLiteral("log_qrz:JA1XYZ;"));
        QVERIFY(warteAuf(QStringLiteral("log_qrz_ist:JA1XYZ")));
        const QStringList z = zeilenMit(QStringLiteral("log_qrz_ist:"));
        QCOMPARE(z.value(0), QStringLiteral("log_qrz_ist:DL1ABC,Hans Muster jun. · Germany · 512 km,JO62,https://cdn-xml.qrz.com/c/dl1abc/foto.jpg;"));
        // http statt https und ein Komma: leer, nicht gekuerzt.
        QCOMPARE(z.value(1), QStringLiteral("log_qrz_ist:OE1BAD,,,;"));
        QCOMPARE(z.value(2), QStringLiteral("log_qrz_ist:JA1XYZ,,,;"));
        TciServer::setRemoteToken(QString());
    }

    void rotorZieleWieDasMenue()
    {
        RadioModel model;
        TciServer server(&model);
        QWebSocket client;
        QVERIFY(aufbauen(server, client));
        AppSettings& st = AppSettings::instance();
        st.setValue(QStringLiteral("RotorPreset1Label"), QStringLiteral("JA, kurz"));
        st.setValue(QStringLiteral("RotorPreset1Deg"), QStringLiteral("40"));
        st.setValue(QStringLiteral("RotorPreset3Deg"), QStringLiteral("270"));
        st.setValue(QStringLiteral("RotorParkDeg"), QStringLiteral("180"));
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("rotor_ziele:;"));
        QVERIFY(warteAuf(QStringLiteral("rotor_ziele_ist:")));
        QCOMPARE(zeilenMit(QStringLiteral("rotor_ziele_ist:")).first(),
                 QStringLiteral("rotor_ziele_ist:JA kurz,40,,,,270,,,180;"));
        for (const char* k : {"RotorPreset1Label", "RotorPreset1Deg", "RotorPreset3Deg", "RotorParkDeg"}) {
            st.remove(QString::fromLatin1(k));
        }
        TciServer::setRemoteToken(QString());
    }

    void txFussWieDasTxApplet()
    {
        RadioModel model;
        model.addSlice();
        model.activeSlice()->setDspMode(DSPMode::USB);
        TciServer server(&model);
        QWebSocket client;
        QVERIFY(aufbauen(server, client));
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("tx_fuss:;"));
        QVERIFY(warteAuf(QStringLiteral("tx_fuss_ist:")));
        const QStringList z = zeilenMit(QStringLiteral("tx_fuss_ist:"));
        QCOMPARE(z.size(), 1);
        const QStringList f = z.first().mid(QStringLiteral("tx_fuss_ist:").size())
                                  .chopped(1).split(QLatin1Char(','));
        // 16 Felder seit 2026-12-14 (PROC an, PROC-Pegel, DEXP an).
        QCOMPARE(f.size(), 16);
        // Schalter wie TxApplet: LEV ab Werk an, sonst aus; APD und Mic ohne
        // Flex leer; PROC aus, Pegel 2 dB (TransmitModel-Vorgabe), DEXP aus.
        QCOMPARE(f.mid(3).join(QLatin1Char(',')), QStringLiteral("0,0,1,0,0,0,,,0,0,0,2,0"));
        // Umschalten kommt an (VOX, EQ an; LEV aus).
        model.transmitModel().setVoxEnabled(true);
        model.transmitModel().setTxEqEnabled(true);
        model.transmitModel().setTxLevelerOn(false);
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("tx_fuss:;"));
        QVERIFY(warteAuf(QStringLiteral("tx_fuss_ist:")));
        const QStringList f2 = zeilenMit(QStringLiteral("tx_fuss_ist:")).first()
            .mid(QStringLiteral("tx_fuss_ist:").size()).chopped(1).split(QLatin1Char(','));
        QCOMPARE(f2.mid(3).join(QLatin1Char(',')), QStringLiteral("1,0,0,1,0,0,,,0,0,0,2,0"));
        // Feld 12: SWR Prot leuchtet, wenn der Schutz anspricht (nur
        // gerechnet -- ingest() mit gedachten Werten, nichts sendet).
        model.swrProt().setEnabled(true);
        for (int i = 0; i < 4; ++i) { model.swrProt().ingest(10.0f, 5.56f, false); }
        QVERIFY(model.swrProt().highSwr());
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("tx_fuss:;"));
        QVERIFY(warteAuf(QStringLiteral("tx_fuss_ist:")));
        QCOMPARE(zeilenMit(QStringLiteral("tx_fuss_ist:")).first().section(QLatin1Char(','), 11, 11), QStringLiteral("1"));
        QCOMPARE(f.at(0), QStringLiteral("PC mic"));
        const QString profil = model.micProfileManager()
            ? model.micProfileManager()->activeProfileName() : QString();
        QCOMPARE(f.at(1), profil);
        QCOMPARE(f.at(2), model.transmitModel().filterDisplayText(DSPMode::USB));
        QVERIFY2(f.at(2).contains(QStringLiteral("BW")), qPrintable(f.at(2)));
        TciServer::setRemoteToken(QString());
    }

    // rx_channel_sensors_ex (2026-12-09): Peak/Avg/Max Bin wie Thetis
    // TCIServer.cs:909-911, Rauschflur als eigener Rahmen.
    void rxSensorenMitPeakUndMaxBin()
    {
        RadioModel model;
        TciServer server(&model);
        QCOMPARE(server.rxZusatzRahmen(-97.1),
                 QStringList{QStringLiteral("rx_channel_sensors_ex:0,0,-97.1,-97.1,-97.1;")});
        server.setRxMesswert(0, -93.2);
        server.setRxMesswert(1, -88.0);
        server.setRxMesswert(2, -121.46);
        server.setRxMesswert(5, -1.0);   // unbekannt: ignoriert
        QCOMPARE(server.rxZusatzRahmen(-97.1),
                 (QStringList{QStringLiteral("rx_channel_sensors_ex:0,0,-93.2,-97.1,-88.0;"),
                              QStringLiteral("rx_rauschflur:0,-121.5;")}));
        server.setRxMesswert(3, 7.26);   // RADE-SNR
        QCOMPARE(server.rxZusatzRahmen(-97.1).value(2), QStringLiteral("rx_rade_snr:0,7.3;"));
    }

    // rx_fuss: (2026-12-08): SNB, RXL, APF-Hz, ATT-Zeile und AGC-AUTO
    // der aktiven Scheibe, wie RxApplet sie zeigt.
    // rx_fuss_set: (2026-12-12): die App bedient SNB, RXL, APF, AUTO und
    // ATT ueber dieselben Setzer wie das RxApplet; nichts davon sendet.
    void rxFussLaesstSichSetzen()
    {
        RadioModel model;
        model.addSlice();
        SliceModel* s = model.activeSlice();
        TciServer server(&model);
        QWebSocket client;
        QVERIFY(aufbauen(server, client));
        const int rx = s->sliceIndex();
        const auto setz = [&](const QString& feld, const QString& wert) -> QStringList {
            m_antworten.clear();
            client.sendTextMessage(QStringLiteral("rx_fuss_set:%1,%2,%3;").arg(rx).arg(feld, wert));
            if (!warteAuf(QStringLiteral("rx_fuss_"))) { return {}; }
            const QString z = m_antworten.first();
            if (!z.startsWith(QStringLiteral("rx_fuss_ist:"))) { return {z}; }
            return z.mid(QStringLiteral("rx_fuss_ist:").size()).chopped(1).split(QLatin1Char(','));
        };
        QStringList f = setz(QStringLiteral("snb"), QStringLiteral("1"));
        QCOMPARE(f.size(), 14);
        QVERIFY(s->snbEnabled());
        QCOMPARE(f.at(0), QStringLiteral("1"));
        f = setz(QStringLiteral("apf"), QStringLiteral("-120"));
        QCOMPARE(s->apfTuneHz(), -120);
        QCOMPARE(f.at(2), QStringLiteral("-120"));
        setz(QStringLiteral("apf"), QStringLiteral("9000"));
        QCOMPARE(s->apfTuneHz(), 500);   // wie m_apfSlider
        setz(QStringLiteral("auto"), QStringLiteral("1"));
        QVERIFY(s->autoAgcEnabled());
        s->setDspMode(DSPMode::USB);
        setz(QStringLiteral("rxl"), QStringLiteral("1"));
        QCOMPARE(s->rxLevelerMode(), RxLevelerMode::Auto);
        setz(QStringLiteral("rxl"), QStringLiteral("0"));
        QCOMPARE(s->rxLevelerMode(), RxLevelerMode::Off);
        // Unbekanntes Feld: Fehler, nichts veraendert.
        f = setz(QStringLiteral("mox"), QStringLiteral("1"));
        QCOMPARE(f.value(0), QStringLiteral("rx_fuss_err:mox;"));
        // ATT: die Liste kommt mit, und ein Eintrag daraus laesst sich waehlen.
        StepAttenuatorController* att = model.stepAttController();
        if (att) {
            f = setz(QStringLiteral("snb"), QStringLiteral("0"));
            const QStringList liste = f.at(11).split(QLatin1Char('|'), Qt::SkipEmptyParts);
            if (!liste.isEmpty()) {
                f = setz(QStringLiteral("preamp"), liste.last());
                QVERIFY2(f.size() == 14, qPrintable(f.join(QLatin1Char(','))));
                if (!att->stepAttEnabled()) { QCOMPARE(f.at(4), liste.last()); }
            }
            att->setMinAttenuation(0);
            att->setMaxAttenuation(31);
            setz(QStringLiteral("att"), QStringLiteral("99"));
            QCOMPARE(att->attenuatorDb(), 31);
        }
    }

    // notch_* (2026-12-12): die App legt Notch-Filter an, verschiebt,
    // verbreitert, schaltet und entfernt sie wie der Panadapter am Mac.
    /// PA-Temperatur an die App (2026-12-15): pa_sensors:,<grad>; im
    /// Sensortakt, dieselbe Zahl wie die Fussleiste -- nur verbunden.
    void paTemperaturImSensortakt()
    {
        RadioModel model;
        model.addSlice();
        model.radioStatus().setPaTemperature(31.42);
        TciServer server(&model);
        QWebSocket client;
        QVERIFY(aufbauen(server, client));
        client.sendTextMessage(QStringLiteral("rx_sensors_enable:true,100;"));
        // Nicht verbunden: keine Zahl, auch wenn eine im Status steht.
        QTest::qWait(600);
        QVERIFY(zeilenMit(QStringLiteral("pa_sensors:")).isEmpty());
        model.setConnectionStateForTest(ConnectionState::Connected);
        QVERIFY(warteAuf(QStringLiteral("pa_sensors:")));
        QCOMPARE(zeilenMit(QStringLiteral("pa_sensors:")).first(), QStringLiteral("pa_sensors:,31.4;"));
        // Hoechstens einmal je Sekunde, obwohl der Takt alle 100 ms laeuft.
        m_antworten.clear();
        QTest::qWait(1500);
        QVERIFY(zeilenMit(QStringLiteral("pa_sensors:")).size() <= 2);
    }

    /// Band Stack aus der App (2026-12-12): Liste, hinzufuegen, umbenennen,
    /// sperren, loeschen -- dieselben Aufrufe wie BandStackApplet.
    void bandstapelAusDerApp()
    {
        RadioModel model;
        RadioInfo info;
        info.macAddress = QStringLiteral("02:00:00:00:BA:12");
        model.setLastRadioInfoForTest(info);
        model.addSlice();
        SliceModel* s = model.activeSlice();
        s->setFrequency(14225000.0);
        s->setDspMode(DSPMode::USB);
        model.setConnectionStateForTest(ConnectionState::Connected);
        BandStackController* stapel = model.bandStack();
        QVERIFY(stapel && stapel->isReady());
        TciServer server(&model);
        QWebSocket client;
        QVERIFY(aufbauen(server, client));
        const auto befehl = [&](const QString& b) -> QString {
            m_antworten.clear();
            client.sendTextMessage(b);
            if (!warteAuf(QStringLiteral("bs_ist:"))) { return {}; }
            return zeilenMit(QStringLiteral("bs_ist:")).last();
        };
        const int vorher = stapel->store().entries(Band::Band20m).size();
        QVERIFY(befehl(QStringLiteral("bs_list:;")).startsWith(QStringLiteral("bs_ist:20m,")));
        s->setFrequency(14123400.0);
        QVERIFY(befehl(QStringLiteral("bs_add:;")).contains(QStringLiteral(":14123400:")));
        QCOMPARE(stapel->store().entries(Band::Band20m).size(), vorher + 1);
        QString id;
        for (const BandStackEntry& e : stapel->store().entries(Band::Band20m)) {
            if (e.frequencyHz == 14123400) { id = e.id; }
        }
        QVERIFY(!id.isEmpty());
        QVERIFY(befehl(QStringLiteral("bs_rename:%1,DX%20Fenster;").arg(id)).contains(QStringLiteral("DX%20Fenster")));
        QCOMPARE(stapel->store().entry(id)->name, QStringLiteral("DX Fenster"));
        befehl(QStringLiteral("bs_lock:%1,1;").arg(id));
        QVERIFY(stapel->store().entry(id)->locked);
        befehl(QStringLiteral("bs_always:%1,1;").arg(id));
        QCOMPARE(stapel->store().specificId(Band::Band20m), id);
        s->setFrequency(14300000.0);
        befehl(QStringLiteral("bs_go:%1;").arg(id));
        QCOMPARE(qint64(s->frequency()), qint64(14123400));
        befehl(QStringLiteral("bs_delete:%1;").arg(id));
        QVERIFY(!stapel->store().entry(id));
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("bs_go:gibtsnicht;"));
        QVERIFY(warteAuf(QStringLiteral("bs_err:")));
    }

    /// RX-Equalizer aus der App (2026-12-12) wie EqApplet, Seite RX.
    void rxEqAusDerApp()
    {
        RadioModel model;
        model.addSlice();
        SliceModel* s = model.activeSlice();
        TciServer server(&model);
        QWebSocket client;
        QVERIFY(aufbauen(server, client));
        const auto befehl = [&](const QString& b) -> QString {
            m_antworten.clear();
            client.sendTextMessage(b);
            if (!warteAuf(QStringLiteral("rx_eq_ist:"))) { return {}; }
            return zeilenMit(QStringLiteral("rx_eq_ist:")).last();
        };
        QVERIFY(befehl(QStringLiteral("rx_eq:;")).endsWith(QStringLiteral(",32|63|125|250|500|1000|2000|4000|8000|16000;")));
        befehl(QStringLiteral("rx_eq_set:on,1;"));
        QVERIFY(s->rxEqEnabled());
        befehl(QStringLiteral("rx_eq_set:band,3,7;"));
        QCOMPARE(s->rxEqBandDb(3), 7);
        befehl(QStringLiteral("rx_eq_set:band,4,99;"));
        QCOMPARE(s->rxEqBandDb(4), SliceModel::kRxEqGainDbMax);
        befehl(QStringLiteral("rx_eq_set:preset,speech;"));
        QCOMPARE(s->rxEqBandDb(0), -12);
        QCOMPARE(s->rxEqBandDb(7), 12);
        // Vom Mac geaendert -> Rundsendung an die App.
        m_antworten.clear();
        s->setRxEqBandDb(0, 2);
        QVERIFY(warteAuf(QStringLiteral("rx_eq_ist:1,0,2|")));
    }

    /// TX-Equalizer aus der App (2026-12-12) wie EqApplet, Seite TX.
    void txEqAusDerApp()
    {
        RadioModel model;
        TransmitModel& tm = model.transmitModel();
        TciServer server(&model);
        QWebSocket client;
        QVERIFY(aufbauen(server, client));
        const auto befehl = [&](const QString& b) -> QString {
            m_antworten.clear();
            client.sendTextMessage(b);
            if (!warteAuf(QStringLiteral("tx_eq_ist:"))) { return {}; }
            return zeilenMit(QStringLiteral("tx_eq_ist:")).last();
        };
        const QString erst = befehl(QStringLiteral("tx_eq:;"));
        QVERIFY2(erst.count(QLatin1Char('|')) == 18, qPrintable(erst));
        befehl(QStringLiteral("tx_eq_set:on,1;"));
        QVERIFY(tm.txEqEnabled());
        befehl(QStringLiteral("tx_eq_set:band,2,5;"));
        QCOMPARE(tm.txEqBand(2), 5);
        befehl(QStringLiteral("tx_eq_set:preset,speech;"));
        QCOMPARE(tm.txEqBand(0), -12);
        QCOMPARE(tm.txEqBand(7), 12);
        befehl(QStringLiteral("tx_eq_set:preset,flat;"));
        QCOMPARE(tm.txEqBand(7), 0);
        // Am Mac geaendert -> Rundsendung an die App.
        m_antworten.clear();
        tm.setTxEqBand(1, 3);
        QVERIFY(warteAuf(QStringLiteral("tx_eq_ist:1,0,0|3|")));
    }

    /// Bakenmonitor aus der App (2026-12-12): Plan, Befehle an MainWindow,
    /// Stand als Rundsendung.
    void bakenAusDerApp()
    {
        RadioModel model;
        model.addSlice();
        TciServer server(&model);
        QStringList befehle;
        server.setBakenBefehl([&](const QString& was, int band) {
            befehle << QStringLiteral("%1 %2").arg(was).arg(band);
            Bakenmonitor m;
            server.meldeBaken(TciServer::bakenIstZeile(m, 2, QStringLiteral("Kein Ton, kurz"), QStringLiteral("RX1"), 0));
        });
        QWebSocket client;
        QVERIFY(aufbauen(server, client));
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("baken:;"));
        QVERIFY(warteAuf(QStringLiteral("baken_ist:")));
        const QString plan = zeilenMit(QStringLiteral("baken_plan:")).value(0);
        QVERIFY(plan.startsWith(QStringLiteral("baken_plan:20m|17m|15m|12m|10m,4U1UN:")));
        QCOMPARE(plan.count(QLatin1Char('|')), 4 + 17);
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("baken_band:3;"));
        QVERIFY(warteAuf(QStringLiteral("baken_ist:0,-1,2,-1,Kein%20Ton%2C%20kurz,RX1,;")));
        client.sendTextMessage(QStringLiteral("baken_start:;"));
        QTRY_COMPARE(befehle, QStringList({QStringLiteral("band 3"), QStringLiteral("start -1")}));
    }

    void notchAusDerApp()
    {
        RadioModel model;
        model.addSlice();
        SliceModel* s = model.activeSlice();
        s->setDspMode(DSPMode::USB);
        s->setFrequency(kMitteHz);
        NotchModel* nm = model.notchModel();
        QVERIFY(nm);
        nm->clear();
        TciServer server(&model);
        QWebSocket client;
        QVERIFY(aufbauen(server, client));
        const auto befehl = [&](const QString& b) -> QString {
            m_antworten.clear();
            client.sendTextMessage(b);
            if (!warteAuf(QStringLiteral("notch_ist:"))) { return {}; }
            return zeilenMit(QStringLiteral("notch_ist:")).last();
        };
        QCOMPARE(befehl(QStringLiteral("notch_list:;")).left(12), QStringLiteral("notch_ist:") + QString::number(nm->globalEnabled() ? 1 : 0) + QLatin1Char(','));
        befehl(QStringLiteral("notch_add:14101000;"));
        QCOMPARE(nm->notches().size(), 1);
        const int id = nm->notches().first().id;
        QCOMPARE(nm->notches().first().widthHz, NotchModel::kDefaultNotchWidthHz);
        befehl(QStringLiteral("notch_add:14102000,narrow;"));
        QCOMPARE(nm->notches().size(), 2);
        QCOMPARE(nm->notches().last().widthHz, NotchModel::kNarrowNotchWidthHz);
        befehl(QStringLiteral("notch_move:%1,14101500;").arg(id));
        QCOMPARE(qRound64(nm->notchById(id)->centerHz), qint64(14101500));
        befehl(QStringLiteral("notch_width:%1,300;").arg(id));
        QCOMPARE(nm->notchById(id)->widthHz, 300.0);
        const QString z = befehl(QStringLiteral("notch_active:%1,0;").arg(id));
        QVERIFY(!nm->notchById(id)->active);
        QVERIFY2(z.contains(QStringLiteral("%1:14101500:300:0").arg(id)), qPrintable(z));
        befehl(QStringLiteral("notch_remove:%1;").arg(id));
        QCOMPARE(nm->notches().size(), 1);
        // Am Mac geaendert: die App hoert es ohne zu fragen.
        m_antworten.clear();
        nm->addNotch(14103000.0);
        QVERIFY(warteAuf(QStringLiteral("notch_ist:")));
        befehl(QStringLiteral("notch_remove_all:;"));
        QCOMPARE(nm->notches().size(), 0);
        // DSP -> TNF (2026-12-13): alle gemeinsam, erstes Feld meldet es.
        // Der Schalter wird gespeichert -- am Ende zuruecksetzen, sonst
        // erbt rxFussWieDasRxApplet ein eingeschaltetes TNF.
        const bool tnfVorher = nm->globalEnabled();
        QVERIFY(befehl(QStringLiteral("notch_tnf:0;")).startsWith(QStringLiteral("notch_ist:0,")));
        QVERIFY(!nm->globalEnabled());
        QVERIFY(befehl(QStringLiteral("notch_tnf:1;")).startsWith(QStringLiteral("notch_ist:1,")));
        QVERIFY(nm->globalEnabled());
        nm->setGlobalEnabled(tnfVorher);
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("notch_tx:1;"));
        QVERIFY(warteAuf(QStringLiteral("notch_err:")));
    }

    // dekoder:1; (2026-12-12): CW-/RTTY-Text fuer die App, mit Vorrat.
    void dekoderTextAnDieApp()
    {
        RadioModel model;
        model.addSlice();
        TciServer server(&model);
        server.meldeDekoderText(QStringLiteral("cw"), QStringLiteral("CQ DE OE5SOS, K;"));
        server.meldeDekoderStatus(QStringLiteral("cw"), QStringLiteral("700 Hz · 20 WPM · AUTO"));
        QWebSocket client;
        QVERIFY(aufbauen(server, client));
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("dekoder:1;"));
        QVERIFY(warteAuf(QStringLiteral("dekoder_status:")));
        QVERIFY(zeilenMit(QStringLiteral("dekoder_vorrat:cw,")).value(0)
                    == QStringLiteral("dekoder_vorrat:cw,CQ%20DE%20OE5SOS%2C%20K%3B;"));
        QCOMPARE(zeilenMit(QStringLiteral("dekoder_vorrat:rtty,")).value(0), QStringLiteral("dekoder_vorrat:rtty,;"));
        m_antworten.clear();
        server.meldeDekoderText(QStringLiteral("rtty"), QStringLiteral("RYRY"));
        QVERIFY(warteAuf(QStringLiteral("dekoder_text:")));
        QCOMPARE(zeilenMit(QStringLiteral("dekoder_text:")).value(0), QStringLiteral("dekoder_text:rtty,RYRY;"));
        // Derselbe Status zweimal geht nur einmal hinaus.
        m_antworten.clear();
        server.meldeDekoderStatus(QStringLiteral("cw"), QStringLiteral("700 Hz · 20 WPM · AUTO"));
        server.meldeDekoderStatus(QStringLiteral("cw"), QStringLiteral("710 Hz · 20 WPM · AUTO"));
        QVERIFY(warteAuf(QStringLiteral("dekoder_status:")));
        QCOMPARE(zeilenMit(QStringLiteral("dekoder_status:")).size(), 1);
        QVERIFY(zeilenMit(QStringLiteral("dekoder_status:")).value(0).startsWith(QStringLiteral("dekoder_status:cw,710")));
    }

    void rxFussWieDasRxApplet()
    {
        RadioModel model;
        model.addSlice();
        SliceModel* s = model.activeSlice();
        TciServer server(&model);
        QWebSocket client;
        QVERIFY(aufbauen(server, client));
        const auto frage = [&]() -> QStringList {
            m_antworten.clear();
            client.sendTextMessage(QStringLiteral("rx_fuss:;"));
            if (!warteAuf(QStringLiteral("rx_fuss_ist:"))) { return {}; }
            return zeilenMit(QStringLiteral("rx_fuss_ist:")).first()
                .mid(QStringLiteral("rx_fuss_ist:").size()).chopped(1).split(QLatin1Char(','));
        };
        QStringList f = frage();
        QCOMPARE(f.size(), 14);
        QCOMPARE(f.at(7), QStringLiteral("0"));   // TNF ab Werk aus (D-a)
        QCOMPARE(f.at(8), QStringLiteral("0"));
        QVERIFY2(f.at(9).isEmpty(), qPrintable(f.at(9)));   // RXL aus: „——“
        // Ohne Alex (Flex, HL2): keine Antennenknoepfe im Kopf.
        model.setCapsForTest(false);
        QCOMPARE(frage().value(10), QStringLiteral("0"));
        QCOMPARE(f.at(6), QString::number(s->agcThreshold()));
        QCOMPARE(f.at(0), QStringLiteral("0"));
        QCOMPARE(f.at(2), QString::number(s->apfTuneHz()));
        QVERIFY2(f.at(3) == QStringLiteral("ATT") || f.at(3).endsWith(QStringLiteral("-ATT")), qPrintable(f.at(3)));
        s->setSnbEnabled(true);
        s->setApfTuneHz(120);
        s->setAutoAgcEnabled(true);
        model.notchModel()->setGlobalEnabled(true);
        s->setDspMode(DSPMode::USB);
        s->setRxLevelerMode(RxLevelerMode::Auto);
        s->setRxLevelerGainDb(6.4);
        f = frage();
        QCOMPARE(f.at(1), QStringLiteral("1"));
        QCOMPARE(f.at(9), QStringLiteral("6"));
        QCOMPARE(f.size(), 14);
        QCOMPARE(f.at(7), QStringLiteral("1"));
        QCOMPARE(f.at(0), QStringLiteral("1"));
        QCOMPARE(f.at(2), QStringLiteral("120"));
        QCOMPARE(f.at(5), QStringLiteral("1"));
        // agc_t: setzt die Schwelle wie der AGC-T-Regler, geklemmt auf -160..0.
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("agc_t:-55;"));
        QVERIFY(warteAuf(QStringLiteral("rx_fuss_ist:")));
        QCOMPARE(s->agcThreshold(), -55);
        QCOMPARE(zeilenMit(QStringLiteral("rx_fuss_ist:")).first().section(QLatin1Char(','), 6, 6), QStringLiteral("-55"));
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("agc_t:40;"));
        QVERIFY(warteAuf(QStringLiteral("rx_fuss_ist:")));
        QCOMPARE(s->agcThreshold(), 0);
        // Mit Empfaengernummer: agc_t:<rx>,<wert>; trifft die genannte
        // Scheibe, auch wenn sie nicht die aktive ist.
        model.addSlice();
        SliceModel* zweite = nullptr;
        for (SliceModel* x : model.slices()) { if (x != s) { zweite = x; } }
        QVERIFY(zweite);
        SliceModel* aktiv = model.activeSlice();
        SliceModel* ziel = (aktiv == zweite) ? s : zweite;
        const int aktivVorher = aktiv->agcThreshold();
        const int id = ziel->sliceIndex();
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("agc_t:%1,-70;").arg(id));
        QVERIFY(warteAuf(QStringLiteral("rx_fuss_ist:")));
        QCOMPARE(ziel->agcThreshold(), -70);
        QCOMPARE(aktiv->agcThreshold(), aktivVorher);
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("rx_fuss:%1;").arg(id));
        QVERIFY(warteAuf(QStringLiteral("rx_fuss_ist:")));
        QCOMPARE(zeilenMit(QStringLiteral("rx_fuss_ist:")).first().section(QLatin1Char(','), 6, 6), QStringLiteral("-70"));
        TciServer::setRemoteToken(QString());
    }

    void neuesGridUndSendeton()
    {
        QTemporaryDir ordner;
        QVERIFY(ordner.isValid());
        const QByteArray alt = qgetenv("LONGPATH_CONFIG_DIR");
        qputenv("LONGPATH_CONFIG_DIR", ordner.path().toUtf8());
        AppSettings::instance().setValue(QStringLiteral("Ft8/SendeTonHz"), 1230);

        RadioModel model;
        model.addSlice();
        model.activeSlice()->setFrequency(kMitteHz);
        SpotModel* sm = model.spotModel();
        QVERIFY(sm);
        auto fund = [&](int nr, const QString& ruf, const QString& mhz,
                        const QString& text) {
            QMap<QString, QString> kvs;
            kvs.insert(QStringLiteral("callsign"), ruf);
            kvs.insert(QStringLiteral("rx_freq"), mhz);
            kvs.insert(QStringLiteral("mode"), QStringLiteral("FT8"));
            kvs.insert(QStringLiteral("source"), QStringLiteral("Longpath"));
            kvs.insert(QStringLiteral("comment"), text);
            kvs.insert(QStringLiteral("lifetime_seconds"), QStringLiteral("120"));
            sm->applySpotStatus(nr, kvs);
        };
        fund(1, QStringLiteral("DL3XYZ"), QStringLiteral("14.100870"),
             QStringLiteral("FT8  CQ DL3XYZ JO62"));     // im Logbuch
        fund(2, QStringLiteral("JA1QRS"), QStringLiteral("14.101412"),
             QStringLiteral("FT8  CQ JA1QRS PM95"));     // neu
        fund(3, QStringLiteral("OK1ABC"), QStringLiteral("14.101590"),
             QStringLiteral("FT8  OE1AAA OK1ABC -12"));  // kein Locator

        auto felder = [&]() {
            m_antworten.clear();
            QMap<QString, QStringList> m;
            TciServer server(&model);
            QWebSocket client;
            if (!aufbauen(server, client)) { return m; }
            client.sendTextMessage(QStringLiteral("spots:0;"));
            if (!warteAuf(QStringLiteral("spots_ok:"))) { return m; }
            for (const QString& z : zeilenMit(QStringLiteral("spot_zeile:"))) {
                const QStringList f = z.mid(QStringLiteral("spot_zeile:").size())
                                          .chopped(1).split(QLatin1Char(','));
                m.insert(f.at(2), f);
            }
            TciServer::setRemoteToken(QString());
            return m;
        };

        // Ohne Logbuch: nichts ist neu.
        QMap<QString, QStringList> m = felder();
        QCOMPARE(m.size(), 3);
        for (const QStringList& f : m) {
            QCOMPARE(f.size(), 15);
            QCOMPARE(f.at(12), QStringLiteral("0"));
            QCOMPARE(f.at(13), QStringLiteral("1230"));
        }

        // Mit Logbuch: JO62 gearbeitet, PM95 nicht.
        {
            QFile log(ordner.path() + QStringLiteral("/logbook.adi"));
            QVERIFY(log.open(QIODevice::WriteOnly | QIODevice::Text));
            log.write("<CALL:6>DL1AAA <GRIDSQUARE:6>JO62QM <MY_GRIDSQUARE:4>PM95 <EOR>\n");
        }
        m = felder();
        QCOMPARE(m.size(), 3);
        QCOMPARE(m.value(QStringLiteral("DL3XYZ")).at(12), QStringLiteral("0"));
        QCOMPARE(m.value(QStringLiteral("JA1QRS")).at(12), QStringLiteral("1"));
        QCOMPARE(m.value(QStringLiteral("OK1ABC")).at(12), QStringLiteral("0"));

        // Feld 15: das Land des Absenders aus cty.dat, wie Ft8Applet::landFuer.
        QCOMPARE(m.value(QStringLiteral("JA1QRS")).at(14), QStringLiteral("Japan"));
        QCOMPARE(m.value(QStringLiteral("DL3XYZ")).at(14), QStringLiteral("Fed. Rep. of Germany"));
        QCOMPARE(m.value(QStringLiteral("OK1ABC")).at(14), QStringLiteral("Czech Republic"));

        AppSettings::instance().setValue(QStringLiteral("Ft8/SendeTonHz"), 1500);
        if (alt.isEmpty()) { qunsetenv("LONGPATH_CONFIG_DIR"); }
        else { qputenv("LONGPATH_CONFIG_DIR", alt); }
    }

    /// Steht das eigene Rufzeichen in der Nachricht -- auch in <...> --,
    /// markiert Longpath die Zeile "an mich"; ein Teilwort zaehlt nicht.
    void anMichEntscheidetLongpath()
    {
        AppSettings::instance().setValue(QStringLiteral("StationCallsign"),
                                         QStringLiteral("OE5SOS"));
        RadioModel model;
        model.addSlice();
        model.activeSlice()->setFrequency(kMitteHz);
        SpotModel* sm = model.spotModel();
        QVERIFY(sm);
        auto fund = [&](int nr, const QString& ruf, const QString& mhz,
                        const QString& text) {
            QMap<QString, QString> kvs;
            kvs.insert(QStringLiteral("callsign"), ruf);
            kvs.insert(QStringLiteral("rx_freq"), mhz);
            kvs.insert(QStringLiteral("mode"), QStringLiteral("FT8"));
            kvs.insert(QStringLiteral("source"), QStringLiteral("Longpath"));
            kvs.insert(QStringLiteral("comment"), text);
            kvs.insert(QStringLiteral("lifetime_seconds"), QStringLiteral("120"));
            sm->applySpotStatus(nr, kvs);
        };
        fund(1, QStringLiteral("DL3XYZ"), QStringLiteral("14.100870"),
             QStringLiteral("FT8  OE5SOS DL3XYZ JO62"));
        fund(2, QStringLiteral("EA7KLM"), QStringLiteral("14.101412"),
             QStringLiteral("FT8  <OE5SOS> EA7KLM -12"));
        fund(3, QStringLiteral("OK1ABC"), QStringLiteral("14.101590"),
             QStringLiteral("FT8  OE5SOSX OK1ABC JN79"));

        TciServer server(&model);
        QWebSocket client;
        QVERIFY(aufbauen(server, client));
        client.sendTextMessage(QStringLiteral("spots:0;"));
        QVERIFY2(warteAuf(QStringLiteral("spots_ok:")), "Keine Abschlusszeile");
        QMap<QString, QString> art;
        for (const QString& z : zeilenMit(QStringLiteral("spot_zeile:"))) {
            const QStringList f = z.mid(QStringLiteral("spot_zeile:").size())
                                      .chopped(1).split(QLatin1Char(','));
            QCOMPARE(f.size(), 15);
            art.insert(f.at(2), f.at(10));
        }
        AppSettings::instance().setValue(QStringLiteral("StationCallsign"), QString());
        QCOMPARE(art.value(QStringLiteral("DL3XYZ")), QStringLiteral("1"));
        QCOMPARE(art.value(QStringLiteral("EA7KLM")), QStringLiteral("1"));
        QCOMPARE(art.value(QStringLiteral("OK1ABC")), QStringLiteral("0"));
    }

    /// spot_remove (2026-12-09): „Remove Spot" wie spotRemoveRequested --
    /// nur der Spot mit diesem Ruf auf dieser Frequenz verschwindet.
    void spotRemoveWieDasMenue()
    {
        RadioModel model;
        model.addSlice();
        model.activeSlice()->setFrequency(kMitteHz);
        SpotModel* sm = model.spotModel();
        spotten(sm, 1, QStringLiteral("OE1DX"), 14.110);
        spotten(sm, 2, QStringLiteral("OE2DX"), 14.090);

        TciServer server(&model);
        QWebSocket client;
        QVERIFY(aufbauen(server, client));

        client.sendTextMessage(QStringLiteral("spot_remove:14110000,oe1dx;"));
        QVERIFY2(warteAuf(QStringLiteral("spot_remove_ok:")), "Keine Antwort");
        QCOMPARE(zeilenMit(QStringLiteral("spot_remove_ok:")).first(), QStringLiteral("spot_remove_ok:1;"));
        QCOMPARE(sm->spots().size(), 1);
        QCOMPARE(sm->spots().first().callsign, QStringLiteral("OE2DX"));

        // Falsche Frequenz: nichts weg.
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("spot_remove:14091000,OE2DX;"));
        QVERIFY(warteAuf(QStringLiteral("spot_remove_ok:")));
        QCOMPARE(zeilenMit(QStringLiteral("spot_remove_ok:")).first(), QStringLiteral("spot_remove_ok:0;"));
        QCOMPARE(sm->spots().size(), 1);
    }

    /// Ein leeres Band ist eine Antwort, kein Schweigen.
    void keineSpotsSagtNull()
    {
        RadioModel model;
        model.addSlice();
        model.activeSlice()->setFrequency(kMitteHz);

        TciServer server(&model);
        QWebSocket client;
        QVERIFY(aufbauen(server, client));

        client.sendTextMessage(QStringLiteral("spots:0;"));
        QVERIFY2(warteAuf(QStringLiteral("spots_ok:")),
                 "Ein leeres Band wurde mit Schweigen beantwortet");
        QCOMPARE(zeilenMit(QStringLiteral("spot_zeile:")).size(), 0);
        QCOMPARE(zeilenMit(QStringLiteral("spots_ok:")).first(),
                 QStringLiteral("spots_ok:0;"));
    }

    /// spot_liste: (2026-12-08) ist die Spot List am Mac: SpotTableModel,
    /// alle Baender, neueste oben, die DisplayRole-Texte je Spalte. Gleicher
    /// Stand -> eine Zeile; Clear leert die Liste, nicht die Marken.
    void spotListeWieSpotHub()
    {
        RadioModel model;
        model.addSlice();
        model.activeSlice()->setFrequency(kMitteHz);
        SpotTableModel* tab = model.spotTableModel();
        QVERIFY(tab);
        tab->clear();
        tab->setOurGridSquare(QStringLiteral("JN67"));
        DxSpot a;
        a.dxCall = QStringLiteral("JA1ABC"); a.freqMhz = 7.0255; a.spotterCall = QStringLiteral("W3LPL");
        a.comment = QStringLiteral("CW 599, big"); a.utcTime = QTime(18, 24); a.source = QStringLiteral("Cluster");
        tab->addSpot(a);
        DxSpot b;
        b.dxCall = QStringLiteral("K1ABC"); b.freqMhz = 14.2855; b.spotterCall = QStringLiteral("POTA");
        b.comment = QStringLiteral("SSB"); b.utcTime = QTime(18, 30); b.source = QStringLiteral("POTA");
        b.reference = QStringLiteral("US-4558"); b.entity = QStringLiteral("US"); b.grid = QStringLiteral("FN42");
        tab->addSpot(b);
        spotten(model.spotModel(), 1, QStringLiteral("OE1DX"), 14.100);

        TciServer server(&model);
        QWebSocket client;
        QVERIFY(aufbauen(server, client));
        auto zeilen = [this](const QString& anfang) {
            QStringList l;
            for (const QString& m : m_antworten) {
                for (const QString& z : m.split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
                    if (z.startsWith(anfang)) { l << z; }
                }
            }
            return l;
        };

        client.sendTextMessage(QStringLiteral("spot_liste:500,;"));
        QVERIFY2(warteAuf(QStringLiteral("spot_liste_ok:")) || !zeilen(QStringLiteral("spot_liste_ok:")).isEmpty(),
                 qPrintable(m_antworten.join(QLatin1Char(' '))));
        const QStringList lz = zeilen(QStringLiteral("spot_lz:"));
        QCOMPARE(lz.size(), 2);
        const QStringList f0 = lz.at(0).mid(8).split(QLatin1Char(','));
        QCOMPARE(f0.size(), 12);
        QCOMPARE(f0.at(0), QStringLiteral("18:30"));
        QCOMPARE(f0.at(1), QStringLiteral("14285.5"));
        QCOMPARE(f0.at(2), QStringLiteral("K1ABC"));
        QCOMPARE(f0.at(5), QStringLiteral("20m"));
        QCOMPARE(f0.at(6), QStringLiteral("SSB"));
        QCOMPARE(f0.at(7), QStringLiteral("US-4558"));
        QCOMPARE(f0.at(8), QStringLiteral("US"));
        QVERIFY2(!f0.at(9).isEmpty() && !f0.at(10).isEmpty(), qPrintable(lz.at(0)));
        QCOMPARE(f0.at(11), QStringLiteral("POTA"));
        // Das Komma im Kommentar ist ein Feldtrenner und faellt heraus.
        QCOMPARE(lz.at(1), QStringLiteral("spot_lz:18:24,7025.5,JA1ABC,CW 599 big,W3LPL,40m,CW,,,,,Cluster"));
        const QStringList ok = zeilen(QStringLiteral("spot_liste_ok:"));
        const QString stand = ok.first().mid(14).section(QLatin1Char(','), 0, 0);
        QCOMPARE(ok.first().section(QLatin1Char(','), 1), QStringLiteral("2"));

        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("spot_liste:500,%1;").arg(stand));
        QVERIFY(warteAuf(QStringLiteral("spot_liste_gleich:")) || !zeilen(QStringLiteral("spot_liste_gleich:")).isEmpty());
        QCOMPARE(zeilen(QStringLiteral("spot_lz:")).size(), 0);

        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("spot_liste_clear:;"));
        QElapsedTimer uhr; uhr.start();
        while (zeilen(QStringLiteral("spot_liste_ok:")).isEmpty() && uhr.elapsed() < 4000) { QTest::qWait(25); }
        QVERIFY2(!zeilen(QStringLiteral("spot_liste_ok:")).isEmpty(), "Clear ohne Antwort");
        QVERIFY(zeilen(QStringLiteral("spot_liste_ok:")).first().endsWith(QStringLiteral(",0")));
        QCOMPARE(tab->rowCount(), 0);
        QCOMPARE(model.spotModel()->spots().size(), 1);   // die Marke im Bild bleibt
    }

    /// Ohne Anmeldung passiert NICHTS — auch keine Antwort.
    void ohneAnmeldungKeineSpots()
    {
        RadioModel model;
        model.addSlice();
        model.activeSlice()->setFrequency(kMitteHz);
        spotten(model.spotModel(), 1, QStringLiteral("OE1DX"), 14.100);

        TciServer server(&model);
        QWebSocket client;
        QVERIFY(aufbauen(server, client, /*anmelden=*/false));

        client.sendTextMessage(QStringLiteral("spots:0;"));
        QTest::qWait(600);   // "es darf nichts passieren" -> warten und sehen
        QVERIFY2(m_antworten.isEmpty(),
                 qPrintable(m_antworten.join(QLatin1Char(' '))));
    }

    /// "Ich kann gerade nicht" ist nicht "da ist nichts". Nur eine der
    /// beiden Auskuenfte heisst: weiterdrehen.
    void fehlenderEmpfaengerIstEinFehlerKeineLeereListe()
    {
        TciServer server(nullptr);   // kein Modell
        QWebSocket client;
        QVERIFY(aufbauen(server, client));

        client.sendTextMessage(QStringLiteral("spots:0;"));
        QVERIFY2(warteAuf(QStringLiteral("spots_err:")),
                 "Ohne Modell kam keine Fehlermeldung");
        QCOMPARE(zeilenMit(QStringLiteral("spots_ok:")).size(), 0);

        // Und ein Empfaenger, den es nicht gibt, genauso.
        RadioModel model;
        model.addSlice();
        TciServer server2(&model);
        QWebSocket client2;
        m_antworten.clear();
        QVERIFY(aufbauen(server2, client2));
        client2.sendTextMessage(QStringLiteral("spots:7;"));
        QVERIFY(warteAuf(QStringLiteral("spots_err:")));
    }

    /// `spots;` ohne Empfaengernummer meint den ersten.
    void ohneNummerGiltDerErste()
    {
        RadioModel model;
        model.addSlice();
        model.activeSlice()->setFrequency(kMitteHz);
        spotten(model.spotModel(), 1, QStringLiteral("OE1DX"), 14.100);

        TciServer server(&model);
        QWebSocket client;
        QVERIFY(aufbauen(server, client));

        client.sendTextMessage(QStringLiteral("spots;"));
        QVERIFY(warteAuf(QStringLiteral("spots_ok:")));
        QCOMPARE(zeilenMit(QStringLiteral("spot_zeile:")).size(), 1);
    }

    /// Der ganze Weg (2026-12-05): ein Fund des eigenen FT8-Dekoders
    /// bringt seinen Zeitversatz ueber RadioModel bis in die Zeile.
    void eigenerFundBringtDt()
    {
        RadioModel model;
        model.addSlice();
        model.activeSlice()->setFrequency(kMitteHz);
        Longpath::DxSpot spot;
        spot.dxCall      = QStringLiteral("K1ABC");
        spot.freqMhz     = 14.1012;
        spot.snr         = -7;
        spot.dtSek       = 0.3;
        spot.dtGemessen  = true;
        spot.comment     = QStringLiteral("FT8  CQ K1ABC FN42");
        spot.source      = QStringLiteral("Longpath");
        spot.spotterCall = QStringLiteral("Longpath");
        model.onNativeFt8Decode(spot);

        TciServer server(&model);
        QWebSocket client;
        QVERIFY(aufbauen(server, client));
        client.sendTextMessage(QStringLiteral("spots:0;"));
        QVERIFY(warteAuf(QStringLiteral("spots_ok:")));
        const QStringList z = zeilenMit(QStringLiteral("spot_zeile:"));
        QCOMPARE(z.size(), 1);
        const QStringList f = z.at(0).mid(QStringLiteral("spot_zeile:").size())
                                  .chopped(1).split(QLatin1Char(','));
        QCOMPARE(f.size(), 15);
        QCOMPARE(f.at(7), QStringLiteral("-7"));
        QCOMPARE(f.at(11), QStringLiteral("0.3"));
    }

    // station: (2026-12-14): der Geraetekasten der Fussleiste fuer die App --
    // Name und Zustand wie StationBlock, nie der TCI-Tarnname. Ohne
    // Verbindung „aus"; ohne Anmeldung keine Antwort.
    void stationWieDerGeraetekasten()
    {
        RadioModel model;
        TciServer server(&model);
        QWebSocket client;
        QVERIFY(aufbauen(server, client));
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("station:;"));
        QVERIFY(warteAuf(QStringLiteral("station_ist:")));
        const QStringList z = zeilenMit(QStringLiteral("station_ist:"));
        QCOMPARE(z.size(), 1);
        QVERIFY(z.at(0).endsWith(QStringLiteral(",aus;")));
        QVERIFY(!z.at(0).contains(QStringLiteral("SunSDR"), Qt::CaseInsensitive));
    }

    // asr (2026-12-14): die Mitschrift des Transcript-Panels als Dekoderart --
    // Vorrat und Status beim Abo, danach laufend.
    void mitschriftWieDasTranscriptPanel()
    {
        RadioModel model;
        TciServer server(&model);
        QWebSocket client;
        QVERIFY(aufbauen(server, client));
        server.meldeDekoderText(QStringLiteral("asr"), QStringLiteral("06:10:00  CQ de OE5SOS   (0.91)\n"));
        server.meldeDekoderStatus(QStringLiteral("asr"), QStringLiteral("Listening"));
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("dekoder:1;"));
        QVERIFY(warteAuf(QStringLiteral("dekoder_status:asr,")));
        QCOMPARE(zeilenMit(QStringLiteral("dekoder_vorrat:asr,")).value(0),
                 QStringLiteral("dekoder_vorrat:asr,06%3A10%3A00%20%20CQ%20de%20OE5SOS%20%20%20%280.91%29%0A;"));
        QCOMPARE(zeilenMit(QStringLiteral("dekoder_status:asr,")).value(0),
                 QStringLiteral("dekoder_status:asr,Listening;"));
        m_antworten.clear();
        server.meldeDekoderText(QStringLiteral("asr"), QStringLiteral("73"));
        QVERIFY(warteAuf(QStringLiteral("dekoder_text:asr,73;")));
    }

    // asr: (2026-12-14): der Mitschreiben-Knopf aus der App und sein Zustand.
    void mitschreibenSchaltenUndMelden()
    {
        RadioModel model;
        TciServer server(&model);
        QWebSocket client;
        QVERIFY(aufbauen(server, client));
        QSignalSpy gewuenscht(&server, &TciServer::asrSchaltenGewuenscht);
        client.sendTextMessage(QStringLiteral("asr:1;"));
        QTRY_COMPARE(gewuenscht.size(), 1);
        QCOMPARE(gewuenscht.at(0).at(0).toBool(), true);
        server.meldeAsrSchalter(true);
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("dekoder:1;"));
        QVERIFY(warteAuf(QStringLiteral("asr_ist:1;")));
        m_antworten.clear();
        server.meldeAsrSchalter(false);
        QVERIFY(warteAuf(QStringLiteral("asr_ist:0;")));
        client.sendTextMessage(QStringLiteral("asr:0;"));
        QTRY_COMPARE(gewuenscht.size(), 2);
        QCOMPARE(gewuenscht.at(1).at(0).toBool(), false);
    }

    // cpu_ist: (2026-12-15): die CPU-Zahl der Fussleiste fuer die App.
    void cpuFuerDieApp()
    {
        RadioModel model;
        TciServer server(&model);
        QWebSocket client;
        QVERIFY(aufbauen(server, client));
        client.sendTextMessage(QStringLiteral("dekoder:1;"));
        QVERIFY(warteAuf(QStringLiteral("dekoder_vorrat:cw,")));
        server.meldeCpu(25.6);
        QVERIFY(warteAuf(QStringLiteral("cpu_ist:26;")));
        m_antworten.clear();
        server.meldeCpu(26.2);              // gleiche ganze Zahl: still
        server.meldeCpu(31.0);
        QVERIFY(warteAuf(QStringLiteral("cpu_ist:31;")));
        QCOMPARE(zeilenMit(QStringLiteral("cpu_ist:26;")).size(), 0);
    }

    // warn_ist: (2026-12-15): OVERLOAD und NO MIC der Fussleiste fuer die App.
    void warnplaetzeFuerDieApp()
    {
        RadioModel model;
        TciServer server(&model);
        QWebSocket client;
        QVERIFY(aufbauen(server, client));
        server.meldeKeinMikro(true);
        client.sendTextMessage(QStringLiteral("dekoder:1;"));
        QVERIFY(warteAuf(QStringLiteral("warn_ist:,0,1;")));
        m_antworten.clear();
        server.meldeUebersteuerung(QStringLiteral("0/1"), true);
        QVERIFY(warteAuf(QStringLiteral("warn_ist:0/1,1,1;")));
        m_antworten.clear();
        server.meldeUebersteuerung(QStringLiteral("0/1"), true);   // gleich: still
        server.meldeKeinMikro(false);
        QVERIFY(warteAuf(QStringLiteral("warn_ist:0/1,1,0;")));
        QCOMPARE(zeilenMit(QStringLiteral("warn_ist:")).size(), 1);
        m_antworten.clear();
        server.meldeUebersteuerung(QString(), true);               // ruhig: nie rot
        QVERIFY(warteAuf(QStringLiteral("warn_ist:,0,0;")));
    }

    // Kanalzug-Profil und TX-Bandbreite aus der App (2026-12-14).
    void stripProfilUndTxBandbreite()
    {
        RadioModel model;
        TciServer server(&model);
        QWebSocket client;
        QVERIFY(aufbauen(server, client));
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("strip_profil:;"));
        QVERIFY(warteAuf(QStringLiteral("strip_profil_ist:")));
        // Name mit Komma und Leerzeichen kommt prozentkodiert an.
        QSignalSpy gewuenscht(&server, &TciServer::stripProfilGewuenscht);
        client.sendTextMessage(QStringLiteral("strip_profil_waehle:Mein%2C%20Profil;"));
        QTRY_COMPARE(gewuenscht.size(), 1);
        QCOMPARE(gewuenscht.at(0).at(0).toString(), QStringLiteral("Mein, Profil"));
        // Strip ein/aus: nur 0 und 1 gelten, Antwort kommt immer.
        QSignalSpy schalten(&server, &TciServer::stripSchaltenGewuenscht);
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("strip_an:1;"));
        QTRY_COMPARE(schalten.size(), 1);
        QCOMPARE(schalten.at(0).at(0).toBool(), true);
        QVERIFY(warteAuf(QStringLiteral("strip_profil_ist:")));
        client.sendTextMessage(QStringLiteral("strip_an:0;"));
        QTRY_COMPARE(schalten.size(), 2);
        QCOMPARE(schalten.at(1).at(0).toBool(), false);
        client.sendTextMessage(QStringLiteral("strip_an:ja;"));
        QTest::qWait(300);
        QCOMPARE(schalten.size(), 2);
        // Stufenuebersicht (2026-12-15): liest, was die Kette sagt.
        model.stripChain()->setStageEnabled(StripChain::Stage::Gate, true);
        model.stripChain()->setStageEnabled(StripChain::Stage::Comp, false);
        // Eigene Reihenfolge wie bei Martin: die Roehre gleich hinter das Entrauschen.
        StripChain::Order reihe = StripChain::defaultOrder();
        {
            auto it = std::find(reihe.begin(), reihe.end(), StripChain::Stage::Tube);
            std::rotate(reihe.begin() + 1, it, it + 1);
        }
        QVERIFY(model.stripChain()->setStageOrder(reihe));
        QString reiheErwartet;
        for (StripChain::Stage st : reihe) { reiheErwartet += (reiheErwartet.isEmpty() ? QString() : QStringLiteral("|")) + QString::number(int(st)); }
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("strip_stufen:;"));
        QVERIFY(warteAuf(QStringLiteral("strip_stufen_ist:")));
        {
            QString z;
            for (const QString& a : m_antworten) { if (a.startsWith(QStringLiteral("strip_stufen_ist:"))) { z = a; } }
            const QStringList f = z.mid(17).chopped(1).split(QLatin1Char(','));
            QCOMPARE(f.size(), 6);
            QCOMPARE(f.at(5), reiheErwartet);
            QCOMPARE(f.at(5).split(QLatin1Char('|')).at(1), QString::number(int(StripChain::Stage::Tube)));
            const QStringList st = f.at(3).split(QLatin1Char('|'));
            QCOMPARE(st.size(), StripChain::kStageCount);
            QCOMPARE(st.at(int(StripChain::Stage::Gate)), QStringLiteral("1"));
            QCOMPARE(st.at(int(StripChain::Stage::Comp)), QStringLiteral("0"));
            QCOMPARE(f.at(4).split(QLatin1Char('|')).size(), StripChain::kInsertCount);
        }
        client.sendTextMessage(QStringLiteral("tx_bw:40,4000;"));
        QTRY_COMPARE(model.transmitModel().filterHigh(), 4000);
        QCOMPARE(model.transmitModel().filterLow(), 40);
        // Unsinn wird verworfen.
        client.sendTextMessage(QStringLiteral("tx_bw:3000,100;"));
        client.sendTextMessage(QStringLiteral("tx_bw:100,99999;"));
        QTest::qWait(300);
        QCOMPARE(model.transmitModel().filterLow(), 40);
        QCOMPARE(model.transmitModel().filterHigh(), 4000);
    }

    void einstellungsSicherungAusDerApp()
    {
        RadioModel model;
        TciServer server(&model);
        QWebSocket client;
        QVERIFY(aufbauen(server, client));
        SettingsBackup b(AppSettings::instance().filePath());
        const int vorher = b.orderedBackups().size();
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("einst_sicherungen:;"));
        QVERIFY(warteAuf(QStringLiteral("einst_sicherungen_ist:%1,").arg(vorher)));
        // Ohne Text keine Sicherung -- wie der Dialog, der ohne Text abbricht.
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("einst_sichern:;"));
        QVERIFY(warteAuf(QStringLiteral("einst_sicherung_err:")));
        QCOMPARE(b.orderedBackups().size(), vorher);
        // Mit Text: eine Kopie mehr, der Text kommt prozentkodiert zurueck.
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("einst_sichern:vor%20Contest%2C%20Test;"));
        const QString kopf = QStringLiteral("einst_sicherungen_ist:%1,").arg(vorher + 1);
        QVERIFY(warteAuf(kopf));
        QString zeile;
        for (const QString& z : m_antworten) { if (z.startsWith(kopf)) { zeile = z; } }
        // Neueste zuerst: <epoch>:0 (von Hand):<bytes>:<text>
        const QString erste = zeile.mid(kopf.size()).section(QLatin1Char('|'), 0, 0);
        QCOMPARE(erste.section(QLatin1Char(':'), 1, 1), QStringLiteral("0"));
        QVERIFY(erste.section(QLatin1Char(':'), 2, 2).toLongLong() > 0);
        QCOMPARE(erste.section(QLatin1Char(':'), 3).chopped(erste.endsWith(QLatin1Char(';')) ? 1 : 0),
                 QStringLiteral("vor%20Contest%2C%20Test"));
        const QList<SettingsBackupInfo> jetzt = b.orderedBackups();
        QCOMPARE(jetzt.size(), vorher + 1);
        QCOMPARE(jetzt.first().description, QStringLiteral("vor Contest, Test"));
        QVERIFY(!jetzt.first().automatic);
        b.removeBackups({ jetzt.first().fullFilePath });
    }

    void wsprSchalterAusDerApp()
    {
        RadioModel model;
        TciServer server(&model);
        QWebSocket client;
        QVERIFY(aufbauen(server, client));
        AppSettings::instance().setValue(QStringLiteral("Wspr/Deep"), QStringLiteral("False"));
        AppSettings::instance().setValue(QStringLiteral("Wspr/ReportToWsprnet"), QStringLiteral("False"));
        // Wie das Applet: der Klick schreibt den Zustand selbst nach AppSettings.
        QSignalSpy gewuenscht(&server, &TciServer::wsprSchalterGewuenscht);
        connect(&server, &TciServer::wsprSchalterGewuenscht, this, [](const QString& n, bool an) {
            AppSettings::instance().setValue(n == QStringLiteral("deep") ? QStringLiteral("Wspr/Deep")
                                                                        : QStringLiteral("Wspr/ReportToWsprnet"),
                                             an ? QStringLiteral("True") : QStringLiteral("False"));
        });
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("wspr_schalter:;"));
        QVERIFY(warteAuf(QStringLiteral("wspr_schalter_ist:0,0")));
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("wspr_schalter:deep,1;"));
        QVERIFY(warteAuf(QStringLiteral("wspr_schalter_ist:1,0")));
        QCOMPARE(gewuenscht.size(), 1);
        QCOMPARE(gewuenscht.at(0).at(0).toString(), QStringLiteral("deep"));
        QCOMPARE(gewuenscht.at(0).at(1).toBool(), true);
        // Unsinn loest nichts aus, beantwortet aber den Stand.
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("wspr_schalter:report,2;"));
        client.sendTextMessage(QStringLiteral("wspr_schalter:laut,1;"));
        QVERIFY(warteAuf(QStringLiteral("wspr_schalter_ist:1,0")));
        QTest::qWait(200);
        QCOMPARE(gewuenscht.size(), 1);
        AppSettings::instance().setValue(QStringLiteral("Wspr/Deep"), QVariant());
        AppSettings::instance().setValue(QStringLiteral("Wspr/ReportToWsprnet"), QVariant());
    }

    void stationOhneAnmeldungSchweigt()
    {
        RadioModel model;
        TciServer server(&model);
        QWebSocket client;
        QVERIFY(aufbauen(server, client, false));
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("station:;"));
        QVERIFY(!warteAuf(QStringLiteral("station_ist:"), 800));
    }
};

QTEST_MAIN(TestTciSpots)
#include "tst_tci_spots.moc"

#else   // HAVE_WEBSOCKETS

#include <QtTest>
class TestTciSpots : public QObject { Q_OBJECT };
QTEST_MAIN(TestTciSpots)
#include "tst_tci_spots.moc"

#endif
