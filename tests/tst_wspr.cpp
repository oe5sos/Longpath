// SPDX-License-Identifier: GPL-3.0-or-later
//
// tst_wspr -- WSPR-Empfang: Dekoder, Fenster-Sammler, Applet.
//
// Das Signal kommt aus wsprds eigenem Kanalsymbol-Erzeuger (derselbe
// wie in Zeus' Rundlauf-Pruefung): 162 Symbole, Vierfach-FSK, 12 kHz.
// Der Pruefstand sendet nichts und braucht kein Funkgeraet.
//
// Modification history (Longpath):
//   2026-12-13 -- Angelegt von Ralph Martin Fischer (OE5SOS),
//                 AI-assisted implementation via Anthropic Claude.

#include <QtTest>
#include <QSignalSpy>
#include <QPushButton>
#include <QTableWidget>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUrlQuery>
#include <QTemporaryDir>
#include <QTimeZone>

#include <cmath>
#include <cstdlib>
#include <cstring>

#include "core/AppSettings.h"
#include "core/WsprDecoder.h"
#include "core/WsprFrequenzen.h"
#include "core/WsprStream.h"
#include "gui/applets/WsprDecoderApplet.h"
#include "models/RadioModel.h"
#include "models/SliceModel.h"

#ifdef LONGPATH_HAS_WSPR
extern "C" int get_wspr_channel_symbols(const char* message, char* hashtab,
                                        char* loctab, unsigned char* symbols);
#endif

using namespace Longpath;

namespace {

constexpr int kRate = WsprDecoder::kSampleRate;

#ifdef LONGPATH_HAS_WSPR
// Ein 114-s-Fenster mit EINER Nachricht ab 1 s, Grundton 1500 Hz, dazu
// gleichverteiltes Rauschen (fester Anfangswert: der Lauf ist wiederholbar).
QVector<float> fenster(const char* nachricht, float rauschen, bool mitSignal)
{
    QVector<float> slot(WsprDecoder::kSlotSamples, 0.0f);
    quint32 z = 12345u;
    for (float& s : slot) {
        z = z * 1664525u + 1013904223u;
        s = rauschen * (float(z >> 8) / float(1u << 24) - 0.5f) * 2.0f;
    }
    if (!mitSignal) { return slot; }

    char msg[32];
    std::snprintf(msg, sizeof msg, "%s", nachricht);
    QByteArray hashtab(32768 * 13, 0);
    QByteArray loctab(32768 * 5, 0);
    unsigned char sym[162];
    if (!get_wspr_channel_symbols(msg, hashtab.data(), loctab.data(), sym)) {
        return {};
    }
    const int sps = 8192;            // Proben je Symbol bei 12 kHz
    const long start = kRate;        // 1 s nach der Minute
    double phase = 0.0;
    for (int s = 0; s < 162; ++s) {
        const double f = 1500.0 + sym[s] * (12000.0 / 8192.0);
        const double dphi = 2.0 * M_PI * f / 12000.0;
        for (int i = 0; i < sps; ++i) {
            const long k = start + long(s) * sps + i;
            if (k >= slot.size()) { break; }
            slot[int(k)] += float(0.3 * std::sin(phase));
            phase += dphi;
        }
    }
    return slot;
}
#endif

// 12 kHz mono -> 48 kHz Stereo (Wiederholung; der Umtaster im Sammler
// filtert den Rest weg).
QVector<float> auf48kStereo(const QVector<float>& mono12k)
{
    QVector<float> out;
    out.resize(mono12k.size() * 4 * 2);
    int o = 0;
    for (float v : mono12k) {
        for (int r = 0; r < 4; ++r) { out[o++] = v; out[o++] = v; }
    }
    return out;
}

constexpr qint64 kT0 = 1'800'000'000'000LL;   // eine gerade Minute (UTC)

} // namespace

class TstWspr : public QObject {
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QVERIFY2(kT0 % WsprStream::kSlotMs == 0, "kT0 muss eine gerade Minute sein");
    }

    // ── Die Nachricht in ihre Teile ─────────────────────────────────
    void nachrichtZerlegt_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<QString>("call");
        QTest::addColumn<QString>("loc");
        QTest::addColumn<int>("dbm");
        QTest::newRow("Typ 1")   << "OE5SOS JN77 30"      << "OE5SOS"   << "JN77"   << 30;
        QTest::newRow("Typ 2")   << "PJ4/K1ABC 37"        << "PJ4/K1ABC"<< ""       << 37;
        QTest::newRow("Typ 3")   << "<KB2UKA> FN30AB 37"  << "KB2UKA"   << "FN30AB" << 37;
        QTest::newRow("Hash offen") << "<...> FN30AB 37"  << "..."      << "FN30AB" << 37;
        QTest::newRow("leer")    << ""                    << ""         << ""       << -1;
    }
    void nachrichtZerlegt()
    {
        QFETCH(QString, text);
        QFETCH(QString, call);
        QFETCH(QString, loc);
        QFETCH(int, dbm);
        const WsprSpot s = wsprSpotAusNachricht(text);
        QCOMPARE(s.call, call);
        QCOMPARE(s.locator, loc);
        QCOMPARE(s.powerDbm, dbm);
    }

    // ── Die Stellen ─────────────────────────────────────────────────
    void frequenzen()
    {
        QCOMPARE(WsprFrequenzen::dialFuerBand(Band::Band20m), qint64(14'095'600));
        QCOMPARE(WsprFrequenzen::dialFuerBand(Band::Band40m), qint64(7'038'600));
        QCOMPARE(WsprFrequenzen::dialFuerBand(Band::GEN), qint64(0));
        QVERIFY(WsprFrequenzen::stehtAufWspr(14'095'600));
        QVERIFY(!WsprFrequenzen::stehtAufWspr(14'074'000));   // FT8, nicht WSPR
    }

    // ── Der Dekoder findet ein echtes WSPR-Signal ───────────────────
    void dekoderFindetSignal()
    {
#ifndef LONGPATH_HAS_WSPR
        QSKIP("WSPR ist in dieser Fassung nicht gebaut (MSVC)");
#else
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        WsprDecoder dec;
        dec.setDataDir(dir.path());
        qRegisterMetaType<QVector<Longpath::WsprSpot>>();
        QSignalSpy spy(&dec, &WsprDecoder::decoded);
        const QVector<float> slot = fenster("OE5SOS JN77 30", 0.05f, true);
        QVERIFY(!slot.isEmpty());
        const QDateTime start = QDateTime::fromMSecsSinceEpoch(kT0, Qt::UTC);
        QVERIFY(dec.decode(slot, 14.0956, start));
        QVERIFY2(spy.wait(120000), "der Dekoder meldet sich nicht");
        const auto funde = spy.first().at(1).value<QVector<WsprSpot>>();
        bool da = false;
        for (const WsprSpot& s : funde) {
            if (s.message == QLatin1String("OE5SOS JN77 30")) {
                da = true;
                QCOMPARE(s.call, QStringLiteral("OE5SOS"));
                QCOMPARE(s.locator, QStringLiteral("JN77"));
                QCOMPARE(s.powerDbm, 30);
                // Dial 14,0956 MHz plus Ton 1500 Hz, auf wenige Hz genau.
                QVERIFY2(std::abs(s.freqMhz - (14.0956 + 1500.0e-6)) < 8e-6,
                         qPrintable(QString::number(s.freqMhz, 'f', 6)));
            }
        }
        QVERIFY2(da, "OE5SOS JN77 30 nicht gefunden");
        // Aufgeraeumt: nur hashtable.txt bleibt.
        QVERIFY(QFile::exists(dir.filePath(QStringLiteral("hashtable.txt"))));
        QVERIFY(!QFile::exists(dir.filePath(QStringLiteral("ALL_WSPR.TXT"))));
#endif
    }

    // Gegenprobe zur Messung: ohne Signal darf nichts gefunden werden --
    // sonst sagte der Fund oben nichts.
    void rauschenErgibtNichts()
    {
#ifndef LONGPATH_HAS_WSPR
        QSKIP("WSPR ist in dieser Fassung nicht gebaut (MSVC)");
#else
        QTemporaryDir dir;
        WsprDecoder dec;
        dec.setDataDir(dir.path());
        qRegisterMetaType<QVector<Longpath::WsprSpot>>();
        QSignalSpy spy(&dec, &WsprDecoder::decoded);
        QVERIFY(dec.decode(fenster("", 0.05f, false), 14.0956,
                           QDateTime::fromMSecsSinceEpoch(kT0, Qt::UTC)));
        QVERIFY(spy.wait(120000));
        QCOMPARE(spy.first().at(1).value<QVector<WsprSpot>>().size(), 0);
#endif
    }

    // ── Ein Fenster je zwei Minuten ─────────────────────────────────
    void sammlerLiefertEinFensterJeZweiMinuten()
    {
        WsprStream st;
        qint64 jetzt = kT0;
        st.setClock([&]() { return jetzt; });
        QSignalSpy bereit(&st, &WsprStream::slotReady);
        QSignalSpy verworfen(&st, &WsprStream::slotVerworfen);

        const QVector<float> eineSekunde(48000 * 2, 0.0f);
        for (int k = 0; k <= 250; ++k) {
            jetzt = kT0 + qint64(k) * 1000;
            st.feedAudio(eineSekunde.constData(), 48000);
        }
        QCOMPARE(bereit.size(), 2);          // bei 120 s und bei 240 s
        QCOMPARE(verworfen.size(), 0);
        const auto proben = bereit.at(0).at(0).value<QVector<float>>();
        QCOMPARE(proben.size(), WsprStream::kSlotSamples);
        QCOMPARE(bereit.at(0).at(1).toDateTime().toMSecsSinceEpoch(), kT0);
        QCOMPARE(bereit.at(1).at(1).toDateTime().toMSecsSinceEpoch(),
                 kT0 + WsprStream::kSlotMs);
    }

    // Beginnt der Ton mitten im Fenster, wird dieses Fenster verworfen --
    // ein halbes dekodiert nichts und sieht aus wie ein toter Dekoder.
    void sammlerVerwirftHalbesFenster()
    {
        WsprStream st;
        qint64 jetzt = kT0;
        st.setClock([&]() { return jetzt; });
        QSignalSpy bereit(&st, &WsprStream::slotReady);
        QSignalSpy verworfen(&st, &WsprStream::slotVerworfen);
        const QVector<float> eineSekunde(48000 * 2, 0.0f);
        for (int k = 30; k <= 250; ++k) {
            jetzt = kT0 + qint64(k) * 1000;
            st.feedAudio(eineSekunde.constData(), 48000);
        }
        QCOMPARE(verworfen.size(), 1);
        QCOMPARE(bereit.size(), 1);          // das volle Fenster danach
    }

    // Steht der Ton (Verbindung weg), schliesst poll() das Fenster
    // trotzdem -- sonst friert die Anzeige ein.
    void pollSchliesstOhneTon()
    {
        WsprStream st;
        qint64 jetzt = kT0;
        st.setClock([&]() { return jetzt; });
        QSignalSpy bereit(&st, &WsprStream::slotReady);
        QSignalSpy verworfen(&st, &WsprStream::slotVerworfen);
        const QVector<float> eineSekunde(48000 * 2, 0.0f);
        for (int k = 0; k < 60; ++k) {
            jetzt = kT0 + qint64(k) * 1000;
            st.feedAudio(eineSekunde.constData(), 48000);
        }
        jetzt = kT0 + WsprStream::kSlotMs + 1000;   // Ton weg, Uhr laeuft
        st.poll();
        QCOMPARE(bereit.size() + verworfen.size(), 1);
        QCOMPARE(bereit.size(), 0);                 // nur 60 s Ton: zu wenig
    }

    // ── Das Applet ──────────────────────────────────────────────────
    void appletListetFundeUndStelltFrequenz()
    {
        RadioModel radio;
        const int id = radio.addSlice();
        SliceModel* slice = radio.sliceById(id);
        QVERIFY(slice);
        slice->setFrequency(14'100'000);
        slice->setDspMode(DSPMode::USB);

        WsprDecoderApplet a(&radio);
        a.setSlice(slice);
        a.show();

        WsprSpot s = wsprSpotAusNachricht(QStringLiteral("OE5SOS JN77 30"));
        s.freqMhz = 14.097100;
        s.snrDb = -12;
        s.dtSec = 0.4f;
        a.zeigeFundeForTest(QDateTime::fromMSecsSinceEpoch(kT0, Qt::UTC), {s});
        QCOMPARE(a.zeilen(), 1);
        QCOMPARE(a.tabelleForTest()->item(0, 5)->text(), QStringLiteral("OE5SOS"));
        QCOMPARE(a.tabelleForTest()->item(0, 6)->text(), QStringLiteral("JN77"));
        QCOMPARE(a.tabelleForTest()->item(0, 3)->text(), QStringLiteral("14.097100"));

        // Der Knopf stellt die WSPR-Stelle des Bandes ein (nur Empfang).
        QVERIFY(a.aufWsprFrequenz());
        QCOMPARE(slice->frequency(), 14'095'600.0);
        QCOMPARE(slice->dspMode(), DSPMode::DIGU);
        // Auf einem Band ohne Stelle bleibt alles, wie es ist.
        slice->setFrequency(4'500'000);
        slice->setDspMode(DSPMode::LSB);
        QVERIFY(!a.aufWsprFrequenz());
        QCOMPARE(slice->frequency(), 4'500'000.0);
        QCOMPARE(slice->dspMode(), DSPMode::LSB);
    }

    // Der ganze Weg: Ton (48 kHz Stereo) -> Sammler -> Dekoder auf
    // eigenem Faden -> Tabelle. Nur die Tonquelle ist nachgebaut.
    void appletDekodiertTonBisInDieTabelle()
    {
#ifndef LONGPATH_HAS_WSPR
        QSKIP("WSPR ist in dieser Fassung nicht gebaut (MSVC)");
#else
        QTemporaryDir dir;
        RadioModel radio;
        const int id = radio.addSlice();
        SliceModel* slice = radio.sliceById(id);
        slice->setFrequency(14'095'600);
        slice->setDspMode(DSPMode::DIGU);

        WsprDecoderApplet a(&radio);
        a.decoderForTest()->setDataDir(dir.path());
        a.setSlice(slice);
        a.show();
        qint64 jetzt = kT0;
        a.streamForTest()->setClock([&]() { return jetzt; });
        a.streamForTest()->reset();

        const QVector<float> ton = auf48kStereo(fenster("OE5SOS JN77 30", 0.05f, true));
        const int proSekunde = 48000 * 2;
        for (int k = 0; k <= 120; ++k) {
            jetzt = kT0 + qint64(k) * 1000;
            const int von = k * proSekunde;
            if (von < ton.size()) {
                const int n = qMin(proSekunde, int(ton.size()) - von);
                a.streamForTest()->feedAudio(ton.constData() + von, n / 2);
            } else {
                const QVector<float> still(proSekunde, 0.0f);
                a.streamForTest()->feedAudio(still.constData(), 48000);
            }
        }
        QTRY_VERIFY_WITH_TIMEOUT(a.zeilen() >= 1, 120000);
        QCOMPARE(a.tabelleForTest()->item(0, 5)->text(), QStringLiteral("OE5SOS"));
#endif
    }

    // REPORT (wsprnet.org): ab Werk aus; an, geht je Fund eine Anfrage an
    // das Ziel -- hier ein Server auf diesem Rechner, nie das Netz.
    void meldetNurMitSchalter()
    {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        QByteArray gelesen;
        connect(&server, &QTcpServer::newConnection, this, [&]() {
            QTcpSocket* s = server.nextPendingConnection();
            connect(s, &QTcpSocket::readyRead, this, [&, s]() {
                gelesen += s->readAll();
                s->write("HTTP/1.1 200 OK\r\nContent-Length: 0\r\n"
                         "Connection: close\r\n\r\n");
                s->disconnectFromHost();
            });
        });
        AppSettings::instance().setValue(QStringLiteral("User/Callsign"),
                                         QStringLiteral("OE5SOS"));
        AppSettings::instance().setValue(QStringLiteral("User/GridSquare"),
                                         QStringLiteral("JN67"));
        AppSettings::instance().setValue(QStringLiteral("Wspr/ReportToWsprnet"),
                                         QStringLiteral("False"));

        RadioModel radio;
        WsprDecoderApplet a(&radio);
        a.setzeMeldeZielForTest(QUrl(QStringLiteral("http://127.0.0.1:%1/post/")
                                         .arg(server.serverPort())));
        a.setzeDialForTest(14.0956);

        WsprSpot f = wsprSpotAusNachricht(QStringLiteral("EA8/DL1ABC JN77 30"));
        f.slotStart = QDateTime(QDate(2026, 12, 13), QTime(20, 4), QTimeZone::UTC);
        f.freqMhz = 14.097100;
        f.snrDb = -21.0f;
        WsprSpot hash = f;
        hash.call = QStringLiteral("...");

        QVERIFY(!a.meldeKnopfForTest()->isChecked());
        a.zeigeFundeForTest(f.slotStart, { f });
        QTest::qWait(300);
        QVERIFY(gelesen.isEmpty());

        // Wie TCI wspr_schalter:report,1 (2026-12-14): derselbe Knopf.
        a.setzeSchalter(QStringLiteral("report"), true);
        QVERIFY(a.meldeKnopfForTest()->isChecked());
        QCOMPARE(AppSettings::instance().value(QStringLiteral("Wspr/ReportToWsprnet")).toString(),
                 QStringLiteral("True"));
        a.zeigeFundeForTest(f.slotStart, { f, hash });
        QTRY_VERIFY(gelesen.contains("\r\n\r\n"));
        QTest::qWait(300);
        QCOMPARE(gelesen.count("GET "), 1);      // der Hash wird nicht gemeldet
        const QByteArray zeile = gelesen.left(gelesen.indexOf("\r\n"));
        for (const char* teil : { "function=wspr", "rcall=OE5SOS", "rgrid=JN67",
                                  "rqrg=14.095600", "date=261213", "time=2004",
                                  "sig=-21", "tqrg=14.097100",
                                  "tcall=EA8%2FDL1ABC", "tgrid=JN77", "dbm=30",
                                  "mode=2" }) {
            QVERIFY2(zeile.contains(teil), teil);
        }
        a.setzeSchalter(QStringLiteral("report"), false);
        QVERIFY(!a.meldeKnopfForTest()->isChecked());
    }
};

QTEST_MAIN(TstWspr)
#include "tst_wspr.moc"
