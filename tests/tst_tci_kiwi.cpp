// Prüfstand: die Kiwi-Wasserfallstreifen fuer die App (TCI, 2026-12-12).
//
//     kiwi_wf:1;  -> kiwi_strip:<nr>,<id>,<name>,<low>,<high>,<ton>,<an>,<eigen>; ...
//                    kiwi_strips:<anzahl>;   dann Zeilen kiwi_wf:<id>,<low>,<high>,<b64>;
//     kiwi_sound:/kiwi_solo:/kiwi_power:/kiwi_zoom:  -> kiwi_ok: oder kiwi_err:
//
// Die Zusagen:
//   * Ohne Anmeldung kein Wort, ohne Abo keine Zeile.
//   * Zeilen gedrosselt (hoechstens 4/s je Kiwi), 256 Werte, dBm+200 je Byte,
//     ein schmales Signal bleibt sichtbar (Maximum je Abschnitt).
//   * Die Knoepfe gehen ans Ziel (MainWindow: dieselben Wege wie am Mac);
//     ein unbekannter Streifen oder ein falscher Wert wird mit Grund abgelehnt.
//   * Ohne Quelle (kein MainWindow): leere Liste, keine Knoepfe.

#ifdef HAVE_WEBSOCKETS

#include <QtTest>
#include <QtEndian>
#include <QSignalSpy>
#include <QWebSocket>

#include "core/AppSettings.h"
#include "core/TciServer.h"
#include "models/RadioModel.h"
#include "TciBurstHelfer.h"

using namespace Longpath;

namespace {
constexpr char kToken[] = "PRUEFTOKEN1234";
}

class TestTciKiwi : public QObject {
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
                    if (m.startsWith(QStringLiteral("kiwi"))) { m_antworten << m; }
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

    QStringList alleMit(const QString& anfang) const
    {
        QStringList r;
        for (const QString& a : m_antworten) {
            if (a.startsWith(anfang)) { r << a; }
        }
        return r;
    }

    static QVector<TciServer::KiwiStreifen> zweiStreifen(bool tonA)
    {
        TciServer::KiwiStreifen a;
        a.id = QStringLiteral("kiwi-a"); a.name = QStringLiteral("Feuerkogel, OE"); a.ton = tonA; a.eigen = true;
        TciServer::KiwiStreifen b;
        b.id = QStringLiteral("kiwi-b"); b.name = QStringLiteral("Twente"); b.an = false;
        return {a, b};
    }

private slots:
    void init() { m_antworten.clear(); }
    void cleanup() { TciServer::setRemoteToken(QString()); }

    /// Der Rahmen einer Zeile: 256 Bytes, dBm+200, Maximum je Abschnitt.
    void zeileIstKompakt()
    {
        QVector<float> bins(1024, -130.0f);
        bins[513] = -47.4f;          // ein schmaler Traeger in der Mitte
        for (int i = 0; i < 4; ++i) { bins[i] = -260.0f; }   // erster Abschnitt unter der Skala
        const QString r = TciServer::kiwiZeileRahmen(QStringLiteral("kiwi-a"), bins, 7000000.0, 7040000.0);
        QVERIFY(r.startsWith(QStringLiteral("kiwi_wf:kiwi-a,7000000,7040000,")));
        QVERIFY(r.endsWith(QLatin1Char(';')));
        const QByteArray roh = QByteArray::fromBase64(r.section(QLatin1Char(','), 3).chopped(1).toLatin1());
        QCOMPARE(roh.size(), TciServer::kKiwiWerte);
        QCOMPARE(int(uchar(roh[0])), 0);                // -260 -> unten abgeschnitten
        QCOMPARE(int(uchar(roh[1])), 70);               // -130 dBm
        QCOMPARE(int(uchar(roh[128])), 153);            // -47 dBm, nicht weggemittelt
        QCOMPARE(int(uchar(roh[127])), 70);
    }

    /// Ohne Anmeldung kein Wort; ohne Quelle eine leere Liste.
    void ohneAnmeldungNichtsOhneQuelleLeer()
    {
        RadioModel model;
        TciServer server(&model);
        QWebSocket client;
        QVERIFY(aufbauen(server, client, false));
        client.sendTextMessage(QStringLiteral("kiwi_wf:1;"));
        QTest::qWait(400);
        QVERIFY(m_antworten.isEmpty());

        QWebSocket zweiter;
        connect(&zweiter, &QWebSocket::textMessageReceived, this,
                [this](const QString& m) { if (m.startsWith(QStringLiteral("kiwi"))) { m_antworten << m; } });
        QSignalSpy auf(&zweiter, &QWebSocket::connected);
        zweiter.open(QUrl(QStringLiteral("ws://127.0.0.1:%1").arg(server.port())));
        QVERIFY(auf.wait(2000));
        zweiter.sendTextMessage(QStringLiteral("auth:%1;").arg(QLatin1String(kToken)));
        QVERIFY(TciTest::warteAufReady(zweiter));
        m_antworten.clear();
        zweiter.sendTextMessage(QStringLiteral("kiwi_wf:1;"));
        QVERIFY(warteAuf(QStringLiteral("kiwi_strips:")));
        QCOMPARE(alleMit(QStringLiteral("kiwi_strips:")).first(), QStringLiteral("kiwi_strips:0;"));
        m_antworten.clear();
        zweiter.sendTextMessage(QStringLiteral("kiwi_sound:kiwi-a,1;"));
        QVERIFY(warteAuf(QStringLiteral("kiwi_err:")));
        QCOMPARE(alleMit(QStringLiteral("kiwi_err:")).first(), QStringLiteral("kiwi_err:sound,kiwi-a,keine Kiwis;"));
    }

    /// Liste, Zeilen mit Drossel, kein Abo = keine Zeile.
    void listeUndZeilen()
    {
        RadioModel model;
        TciServer server(&model);
        server.setKiwiStreifenQuelle([]() { return zweiStreifen(true); });
        QWebSocket client;
        QVERIFY(aufbauen(server, client));

        QVector<float> bins(512, -120.0f);
        server.kiwiZeile(QStringLiteral("kiwi-a"), bins, 7100000.0, 7140000.0);
        QTest::qWait(300);
        QVERIFY(alleMit(QStringLiteral("kiwi_wf:")).isEmpty());   // kein Abo

        client.sendTextMessage(QStringLiteral("kiwi_wf:1;"));
        QVERIFY(warteAuf(QStringLiteral("kiwi_strips:")));
        const QStringList streifen = alleMit(QStringLiteral("kiwi_strip:"));
        QCOMPARE(streifen.size(), 2);
        // Komma im Namen faellt weg, der Bereich der letzten Zeile steht drin.
        QCOMPARE(streifen.at(0), QStringLiteral("kiwi_strip:0,kiwi-a,Feuerkogel OE,7100000,7140000,1,1,1,0;"));
        QCOMPARE(streifen.at(1), QStringLiteral("kiwi_strip:1,kiwi-b,Twente,0,0,0,0,0,0;"));
        QCOMPARE(alleMit(QStringLiteral("kiwi_strips:")).first(), QStringLiteral("kiwi_strips:2;"));

        // Zehn Zeilen in einem Zug: nur eine geht hinaus (Drossel 250 ms).
        m_antworten.clear();
        for (int i = 0; i < 10; ++i) {
            server.kiwiZeile(QStringLiteral("kiwi-a"), bins, 7100000.0, 7140000.0);
        }
        QVERIFY(warteAuf(QStringLiteral("kiwi_wf:kiwi-a,")));
        QTest::qWait(150);
        QCOMPARE(alleMit(QStringLiteral("kiwi_wf:")).size(), 1);
        QTest::qWait(TciServer::kKiwiZeileMs + 20);
        server.kiwiZeile(QStringLiteral("kiwi-a"), bins, 7100000.0, 7140000.0);
        QTRY_COMPARE_WITH_TIMEOUT(alleMit(QStringLiteral("kiwi_wf:")).size(), 2, 2000);

        // Abbestellen: Ruhe.
        client.sendTextMessage(QStringLiteral("kiwi_wf:0;"));
        QTest::qWait(200);
        m_antworten.clear();
        QTest::qWait(TciServer::kKiwiZeileMs + 20);
        server.kiwiZeile(QStringLiteral("kiwi-a"), bins, 7100000.0, 7140000.0);
        QTest::qWait(300);
        QVERIFY(alleMit(QStringLiteral("kiwi_wf:")).isEmpty());
    }

    /// Die Knoepfe gehen ans Ziel, mit Antwort; danach kommt die Liste neu.
    void knoepfeGehenAnsZiel()
    {
        RadioModel model;
        TciServer server(&model);
        bool tonA = false;
        server.setKiwiStreifenQuelle([&tonA]() { return zweiStreifen(tonA); });
        QStringList befehle;
        server.setKiwiStreifenZiel([&](const QString& b, const QString& id, int w) -> QString {
            befehle << QStringLiteral("%1/%2/%3").arg(b, id).arg(w);
            if (b == QStringLiteral("solo") && id == QStringLiteral("kiwi-b")) { return QStringLiteral("erst einschalten"); }
            if (b == QStringLiteral("sound")) { tonA = w != 0; }
            return {};
        });
        QWebSocket client;
        QVERIFY(aufbauen(server, client));
        client.sendTextMessage(QStringLiteral("kiwi_wf:1;"));
        QVERIFY(warteAuf(QStringLiteral("kiwi_strips:")));

        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("kiwi_sound:kiwi-a,1;"));
        QVERIFY(warteAuf(QStringLiteral("kiwi_ok:")));
        QCOMPARE(alleMit(QStringLiteral("kiwi_ok:")).first(), QStringLiteral("kiwi_ok:sound,kiwi-a;"));
        QVERIFY(warteAuf(QStringLiteral("kiwi_strips:")));   // neu, mit Ton an
        QVERIFY(alleMit(QStringLiteral("kiwi_strip:0,")).first().contains(QStringLiteral(",1,1,1,0;")));

        client.sendTextMessage(QStringLiteral("kiwi_zoom:kiwi-a,+1;"));
        client.sendTextMessage(QStringLiteral("kiwi_zoom:kiwi-a,-1;"));
        client.sendTextMessage(QStringLiteral("kiwi_power:kiwi-b,0;"));
        client.sendTextMessage(QStringLiteral("kiwi_solo:kiwi-a;"));
        QTRY_COMPARE_WITH_TIMEOUT(befehle.size(), 5, 3000);
        QCOMPARE(befehle, (QStringList{QStringLiteral("sound/kiwi-a/1"), QStringLiteral("zoom/kiwi-a/1"),
                                       QStringLiteral("zoom/kiwi-a/-1"), QStringLiteral("power/kiwi-b/0"),
                                       QStringLiteral("solo/kiwi-a/0")}));

        // Ablehnungen mit Grund -- und das Ziel sieht sie nicht.
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("kiwi_solo:kiwi-b;"));
        client.sendTextMessage(QStringLiteral("kiwi_sound:kiwi-x,1;"));
        client.sendTextMessage(QStringLiteral("kiwi_zoom:kiwi-a,7;"));
        client.sendTextMessage(QStringLiteral("kiwi_power:kiwi-a,vielleicht;"));
        QTRY_COMPARE_WITH_TIMEOUT(alleMit(QStringLiteral("kiwi_err:")).size(), 4, 3000);
        QCOMPARE(alleMit(QStringLiteral("kiwi_err:")),
                 (QStringList{QStringLiteral("kiwi_err:solo,kiwi-b,erst einschalten;"),
                              QStringLiteral("kiwi_err:sound,kiwi-x,kein solcher Streifen;"),
                              QStringLiteral("kiwi_err:zoom,kiwi-a,falscher Wert;"),
                              QStringLiteral("kiwi_err:power,kiwi-a,falscher Wert;")}));
        QCOMPARE(befehle.size(), 6);   // nur das Solo an kiwi-b kam beim Ziel an
    }

    /// 2026-12-12: Verzeichnis, dazu, weg, Lautstaerke, Ton an die App.
    void zusatzUndTon()
    {
        RadioModel model;
        TciServer server(&model);
        server.setKiwiStreifenQuelle([]() { return zweiStreifen(true); });
        QStringList befehle;
        server.setKiwiZusatz([&](const QString& b, const QStringList& a) -> QString {
            befehle << b + QLatin1Char('/') + a.join(QLatin1Char('|'));
            if (b == QStringLiteral("close") && a.value(0) == QStringLiteral("kiwi-x")) {
                return QStringLiteral("kein solcher Kiwi");
            }
            return {};
        });
        QWebSocket client;
        QVERIFY(aufbauen(server, client));
        client.sendTextMessage(QStringLiteral("kiwi_wf:1;"));
        QVERIFY(warteAuf(QStringLiteral("kiwi_strips:")));

        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("kiwi_dir:;"));
        client.sendTextMessage(QStringLiteral("kiwi_add:relais-fk.flupo.org%3A8073,Feuerkogel%2C%20OE;"));
        client.sendTextMessage(QStringLiteral("kiwi_vol:kiwi-a,-6;"));
        client.sendTextMessage(QStringLiteral("kiwi_close:kiwi-x;"));
        QTRY_COMPARE_WITH_TIMEOUT(befehle.size(), 4, 3000);
        QCOMPARE(befehle, (QStringList{QStringLiteral("dir/"),
                                       QStringLiteral("add/relais-fk.flupo.org:8073|Feuerkogel, OE"),
                                       QStringLiteral("vol/kiwi-a|-6"),
                                       QStringLiteral("close/kiwi-x")}));
        QTRY_VERIFY_WITH_TIMEOUT(alleMit(QStringLiteral("kiwi_err:close")).size() == 1, 2000);
        QCOMPARE(alleMit(QStringLiteral("kiwi_err:close")).first(),
                 QStringLiteral("kiwi_err:close,kiwi-x,kein solcher Kiwi;"));

        // Das Verzeichnis geht an die Abonnenten.
        m_antworten.clear();
        TciServer::KiwiVerzeichnisEintrag e;
        e.endpoint = QStringLiteral("kiwi.example.org:8073"); e.name = QStringLiteral("Linz, OE");
        e.km = 42; e.users = 1; e.usersMax = 4;
        server.kiwiVerzeichnis({e}, {});
        QVERIFY(warteAuf(QStringLiteral("kiwi_dirs:")));
        QCOMPARE(alleMit(QStringLiteral("kiwi_dir:")).first(),
                 QStringLiteral("kiwi_dir:0,kiwi.example.org:8073,Linz OE,42,1,4;"));

        // Ton: ohne Abo nichts, mit Abo ein Rahmen Empfaenger 8, 12 kHz, mono int16.
        QList<QByteArray> rahmen;
        connect(&client, &QWebSocket::binaryMessageReceived, this,
                [&rahmen](const QByteArray& b) { rahmen << b; });
        QByteArray pcm(480 * 2 * int(sizeof(float)), char(0));   // 480 Bilder stereo
        float* f = reinterpret_cast<float*>(pcm.data());
        for (int i = 0; i < 960; ++i) { f[i] = 0.5f; }
        server.kiwiTon(QStringLiteral("kiwi-a"), pcm, 1.0f);
        QTest::qWait(200);
        QVERIFY(rahmen.isEmpty());
        client.sendTextMessage(QStringLiteral("kiwi_ton:1;"));
        QTest::qWait(200);
        server.kiwiTon(QStringLiteral("kiwi-a"), pcm, 1.0f);
        QTRY_COMPARE_WITH_TIMEOUT(rahmen.size(), 1, 2000);
        const QByteArray& r = rahmen.first();
        const auto u32 = [&r](int o) { return qFromLittleEndian<quint32>(r.constData() + o); };
        QCOMPARE(u32(0), quint32(TciServer::kKiwiTonEmpfaenger));
        QCOMPARE(u32(4), quint32(12000));
        QCOMPARE(u32(8), quint32(0));     // int16
        QCOMPARE(u32(20), quint32(240));  // 480 Bilder → 240 mono
        QCOMPARE(u32(24), quint32(1));    // RX-Audio
        QCOMPARE(u32(28), quint32(1));    // mono
        QCOMPARE(r.size(), 64 + 240 * 2);
        // Ein zweiter Kiwi kommt nicht dazwischen, solange der erste laeuft.
        server.kiwiTon(QStringLiteral("kiwi-b"), pcm, 1.0f);
        QTest::qWait(200);
        QCOMPARE(rahmen.size(), 1);
    }
};

QTEST_MAIN(TestTciKiwi)
#include "tst_tci_kiwi.moc"

#else   // HAVE_WEBSOCKETS

#include <QtTest>
class TestTciKiwi : public QObject { Q_OBJECT };

QTEST_MAIN(TestTciKiwi)
#include "tst_tci_kiwi.moc"

#endif
