// Prüfstand: den Rotor vom Telefon drehen — und vor allem, wann NICHT.
//
// Am anderen Ende der Leitung steht ein Mast mit einer Antenne darauf. Er
// dreht minutenlang ohne weiteres Zutun, und niemand steht daneben. Darum
// gilt hier dieselbe Strenge wie beim Senden und nicht die beim Loggen:
//
//     rotor:;           -> rotor_ist:<grad>,<zustand>,<frisch 0|1>,<beschreibung>,<letzter fehler>;
//
// `<zustand>` ist seit dem 2026-10-07 ein NAME (getrennt, verbindet, bereit,
// dreht, fehler). Vorher war es die Nummer aus RotorController::State, und
// damit kannten zwei Stellen dieselbe Zaehlung -- diese Aufzaehlung und
// `handfunke/rotor.js`. Geprueft wurde das Feld ueberhaupt nicht.
//     rotor_to:<grad>;  -> rotor_ok:<grad>;   oder rotor_err:<grund>;
//     rotor_stop:;      -> rotor_ok:stop;     oder rotor_err:<grund>;
//
// Die Zusagen, die hier festgehalten sind:
//
//   * ABFRAGEN darf jeder angemeldete Client. Hinsehen bewegt nichts.
//   * DREHEN nur mit TciAllowRemoteRotor=True. Ab Werk steht das auf False,
//     und genau das ist der Punkt: wer die Vorgabe versehentlich umdreht,
//     fällt hier auf.
//   * Eine Ablehnung kommt MIT Grund. Ein stummes Nein ist auf einer
//     Fernbedienung nicht von einem Defekt zu unterscheiden — und bei einem
//     Rotor sieht man zehn Sekunden lang ohnehin nichts.
//   * "Es gibt hier keinen Rotor" ist eine andere Auskunft als "er steht auf
//     0 Grad". Nur eine davon heißt: such nicht weiter.
//   * Eine unbrauchbare Peilung dreht NICHT nach Norden (siehe
//     tst_rotor_peilung — `toDouble()` macht aus "" eine 0, und 0 ist Nord).

#ifdef HAVE_WEBSOCKETS

#include <QtTest>
#include <QSignalSpy>
#include <cmath>
#include <QWebSocket>
#include <QNetworkRequest>

#include "core/AppSettings.h"
#include "core/RotorController.h"
#include "core/RufPeilung.h"
#include "core/TciServer.h"
#include "models/RadioModel.h"
#include "TciBurstHelfer.h"

using namespace Longpath;

namespace {
constexpr char kToken[] = "PRUEFTOKEN1234";

/// Ein Rotor aus Pappe: merkt sich, was ihm gesagt wurde, und dreht nichts.
class RotorAttrappe : public RotorController {
    Q_OBJECT
public:
    using RotorController::RotorController;
    QString description() const override { return QStringLiteral("Attrappe"); }
    State state() const override { return m_state; }
    double azimuth() const override { return m_az; }
    bool hasFreshPosition() const override { return m_frisch; }
    void connectToRotor() override {}
    void disconnectFromRotor() override {}
    void moveTo(double az) override { m_ziele.append(az); }
    void stop() override { m_haltRufe++; }

    State  m_state{State::Idle};
    double m_az{143.0};
    bool   m_frisch{true};
    QVector<double> m_ziele;
    int    m_haltRufe{0};
};
}  // namespace

class TestTciRotor : public QObject {
    Q_OBJECT

private:
    QStringList m_antworten;

    bool aufbauen(TciServer& server, QWebSocket& client, bool drehenFrei,
                  bool anmelden = true)
    {
        AppSettings::instance().setValue(QStringLiteral("TciAllowRemoteRotor"),
            drehenFrei ? QStringLiteral("True") : QStringLiteral("False"));
        if (!TciServer::setRemoteToken(QString::fromLatin1(kToken))) { return false; }
        if (!server.start(0)) { return false; }
        server.setTreatAllClientsAsRemoteForTest(true);

        connect(&client, &QWebSocket::textMessageReceived, this,
                [this](const QString& m) {
                    if (m.startsWith(QStringLiteral("rotor")) || m.startsWith(QStringLiteral("station_grid"))) { m_antworten << m; }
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

    QString ersteMit(const QString& anfang) const
    {
        for (const QString& a : m_antworten) {
            if (a.startsWith(anfang)) { return a; }
        }
        return {};
    }

private slots:
    void init() { m_antworten.clear(); }
    void cleanup()
    {
        TciServer::setRemoteToken(QString());
        auto& s = AppSettings::instance();
        s.setValue(QStringLiteral("Rotor/LimitOn"), QStringLiteral("False"));
        s.setValue(QStringLiteral("StationGridSquare"), QString());
    }

    // ── Peilung zu einem Rufzeichen (2026-11-26) ────────────────────────
    //
    // An der Station ist der Osten durch einen Berg verstellt: erlaubt ist
    // nur 180 -> 360 im Uhrzeigersinn. Nach Japan heisst das: kurzer Weg
    // (um 40 Grad) gesperrt, langer Weg (um 220 Grad) frei. Genau das muss
    // die Antwort sagen -- und sie darf dabei nichts drehen, auch nicht mit
    // Freigabe.
    void peilungSagtWelcherWegFreiIst()
    {
        auto& s = AppSettings::instance();
        s.setValue(QStringLiteral("StationGridSquare"), QStringLiteral("JN67"));
        s.setValue(QStringLiteral("Rotor/LimitOn"), QStringLiteral("True"));
        s.setValue(QStringLiteral("Rotor/LimitFromDeg"), 180.0);
        s.setValue(QStringLiteral("Rotor/LimitToDeg"), 0.0);

        RadioModel model;
        RotorAttrappe rot;
        rot.m_az = 270.0; rot.m_frisch = true;
        model.setRotor(&rot);
        TciServer server(&model);
        QWebSocket client;
        QVERIFY2(aufbauen(server, client, /*drehenFrei=*/true), "Aufbau gescheitert");

        client.sendTextMessage(QStringLiteral("rotor_peilung:ja1qrs;"));
        QVERIFY2(warteAuf(QStringLiteral("rotor_peilung:")),
                 qPrintable(m_antworten.join(QLatin1Char(' '))));
        const QStringList f = ersteMit(QStringLiteral("rotor_peilung:"))
                                  .mid(QStringLiteral("rotor_peilung:").size())
                                  .chopped(1).split(QLatin1Char(','));
        QCOMPARE(f.size(), 8);
        QCOMPARE(f.at(0), QStringLiteral("JA1QRS"));
        QCOMPARE(f.at(7), QStringLiteral("land"));   // Mitte des Landes
        const double kurz = f.at(1).toDouble();
        const double lang = f.at(4).toDouble();
        QVERIFY2(kurz > 20.0 && kurz < 70.0, qPrintable(f.at(1)));
        QVERIFY2(std::abs(lang - (kurz + 180.0)) < 0.2, qPrintable(f.at(4)));
        QVERIFY2(f.at(2).toInt() > 8000 && f.at(2).toInt() < 10000, qPrintable(f.at(2)));
        QCOMPARE(f.at(3), QStringLiteral("Japan"));
        QCOMPARE(f.at(5), QStringLiteral("0"));      // kurz: hinter dem Berg
        QCOMPARE(f.at(6), QStringLiteral("1"));      // lang: frei
        QVERIFY2(rot.m_ziele.isEmpty(), "eine Peilung darf nichts drehen");
    }

    // ── Peilung zu einem Locator (2026-11-27) ───────────────────────────
    //
    // Statt des Rufzeichens ein Locator: dann gilt genau dieser Ort, nicht
    // die Mitte eines Landes. PM95 ist Tokio -- derselbe Berg, dieselbe
    // Antwort auf "welcher Weg": kurz gesperrt, lang frei. Klein geschrieben,
    // wie man es am Telefon tippt. `<land>` bleibt leer, `<quelle>` sagt
    // `locator`. Und auch hier: nichts dreht sich.
    void peilungZuEinemLocator()
    {
        auto& s = AppSettings::instance();
        s.setValue(QStringLiteral("StationGridSquare"), QStringLiteral("JN67"));
        s.setValue(QStringLiteral("Rotor/LimitOn"), QStringLiteral("True"));
        s.setValue(QStringLiteral("Rotor/LimitFromDeg"), 180.0);
        s.setValue(QStringLiteral("Rotor/LimitToDeg"), 0.0);

        RadioModel model;
        RotorAttrappe rot;
        rot.m_az = 270.0; rot.m_frisch = true;
        model.setRotor(&rot);
        TciServer server(&model);
        QWebSocket client;
        QVERIFY2(aufbauen(server, client, /*drehenFrei=*/true), "Aufbau gescheitert");

        client.sendTextMessage(QStringLiteral("rotor_peilung:pm95tq;"));
        QVERIFY2(warteAuf(QStringLiteral("rotor_peilung:")),
                 qPrintable(m_antworten.join(QLatin1Char(' '))));
        const QStringList f = ersteMit(QStringLiteral("rotor_peilung:"))
                                  .mid(QStringLiteral("rotor_peilung:").size())
                                  .chopped(1).split(QLatin1Char(','));
        QCOMPARE(f.size(), 8);
        QCOMPARE(f.at(0), QStringLiteral("PM95TQ"));
        const double kurz = f.at(1).toDouble();
        const double lang = f.at(4).toDouble();
        QVERIFY2(kurz > 25.0 && kurz < 55.0, qPrintable(f.at(1)));
        QVERIFY2(std::abs(lang - (kurz + 180.0)) < 0.2, qPrintable(f.at(4)));
        QVERIFY2(f.at(2).toInt() > 8500 && f.at(2).toInt() < 9800, qPrintable(f.at(2)));
        QCOMPARE(f.at(3), QString());                 // kein Land
        QCOMPARE(f.at(5), QStringLiteral("0"));       // kurz: hinter dem Berg
        QCOMPARE(f.at(6), QStringLiteral("1"));       // lang: frei
        QCOMPARE(f.at(7), QStringLiteral("locator"));
        QVERIFY2(rot.m_ziele.isEmpty(), "eine Peilung darf nichts drehen");
    }

    /// Ein Locator ist kein Rufzeichen und umgekehrt.
    void locatorOderRufzeichen()
    {
        QVERIFY(RufPeilung::istLocator(QStringLiteral("JN78")));
        QVERIFY(RufPeilung::istLocator(QStringLiteral("jn78ab")));
        QVERIFY(!RufPeilung::istLocator(QStringLiteral("OE5SOS")));
        QVERIFY(!RufPeilung::istLocator(QStringLiteral("JA1QRS")));
        QVERIFY(!RufPeilung::istLocator(QStringLiteral("DL1ABC")));
        QVERIFY(!RufPeilung::istLocator(QStringLiteral("ZZ99")));   // ueber R
        QVERIFY(!RufPeilung::istLocator(QStringLiteral("JN7")));
    }

    /// Ohne eigenen Locator keine Richtung -- und kein geratener Wert.
    void peilungOhneEigenenLocatorSagtWarum()
    {
        AppSettings::instance().setValue(QStringLiteral("StationGridSquare"), QString());
        RadioModel model;
        TciServer server(&model);
        QWebSocket client;
        QVERIFY(aufbauen(server, client, false));
        client.sendTextMessage(QStringLiteral("rotor_peilung:JA1QRS;"));
        QVERIFY(warteAuf(QStringLiteral("rotor_peilung_err:")));
        QCOMPARE(ersteMit(QStringLiteral("rotor_peilung_err:")),
                 QStringLiteral("rotor_peilung_err:JA1QRS,eigener locator fehlt;"));
    }

    /// Ausserhalb des Drehbereichs dreht der Rotor nicht -- und die Antwort
    /// sagt das. Bis 2026-11-26 kam `rotor_ok`, und die App zeigte
    /// "angenommen" fuer eine Antenne, die stehen blieb.
    void drehenAusserhalbDesBereichsWirdAbgelehnt()
    {
        auto& s = AppSettings::instance();
        s.setValue(QStringLiteral("Rotor/LimitOn"), QStringLiteral("True"));
        s.setValue(QStringLiteral("Rotor/LimitFromDeg"), 180.0);
        s.setValue(QStringLiteral("Rotor/LimitToDeg"), 0.0);
        RadioModel model;
        RotorAttrappe rot;
        rot.m_az = 270.0; rot.m_frisch = true;
        model.setRotor(&rot);
        TciServer server(&model);
        QWebSocket client;
        QVERIFY(aufbauen(server, client, /*drehenFrei=*/true));
        client.sendTextMessage(QStringLiteral("rotor_to:42;"));
        QVERIFY(warteAuf(QStringLiteral("rotor_err:")));
        QCOMPARE(ersteMit(QStringLiteral("rotor_err:")),
                 QStringLiteral("rotor_err:ausserhalb des drehbereichs;"));
        QVERIFY(rot.m_ziele.isEmpty());
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("rotor_to:222;"));
        QVERIFY(warteAuf(QStringLiteral("rotor_ok:")));
        QCOMPARE(rot.m_ziele.size(), 1);
    }

    /// Hinsehen bewegt nichts — und darf darum immer.
    void abfragenGehtAuchOhneFreigabe()
    {
        RadioModel model;
        RotorAttrappe rot;
        rot.m_az = 143.5; rot.m_frisch = true;
        model.setRotor(&rot);

        TciServer server(&model);
        QWebSocket client;
        QVERIFY2(aufbauen(server, client, /*drehenFrei=*/false), "Aufbau gescheitert");

        client.sendTextMessage(QStringLiteral("rotor:;"));
        QVERIFY2(warteAuf(QStringLiteral("rotor_ist:")), "Keine Antwort auf rotor:");
        const QStringList f = ersteMit(QStringLiteral("rotor_ist:"))
                                  .mid(QStringLiteral("rotor_ist:").size())
                                  .chopped(1).split(QLatin1Char(','));
        QCOMPARE(f.size(), 5);
        QCOMPARE(f.at(0), QStringLiteral("143.5"));
        QCOMPARE(f.at(1), QStringLiteral("bereit"));     // ein NAME, keine Zahl
        QCOMPARE(f.at(2), QStringLiteral("1"));          // frisch
        QCOMPARE(f.at(3), QStringLiteral("Attrappe"));   // wie „Rotator connected — %1"
        QCOMPARE(f.at(4), QString());                    // noch kein Fehler
        QVERIFY(rot.m_ziele.isEmpty());                  // nichts gedreht
    }

    /// Feld 5 traegt die letzte Fehlermeldung wie „Rotator: %1" am Mac.
    void letzterFehlerInFeldFuenf()
    {
        RadioModel model;
        RotorAttrappe rot;
        model.setRotor(&rot);
        emit rot.errorOccurred(QStringLiteral("rotctld: RPRT -1, then ok"));
        TciServer server(&model);
        QWebSocket client;
        QVERIFY(aufbauen(server, client, false));
        client.sendTextMessage(QStringLiteral("rotor:;"));
        QVERIFY(warteAuf(QStringLiteral("rotor_ist:")));
        QCOMPARE(ersteMit(QStringLiteral("rotor_ist:")),
                 QStringLiteral("rotor_ist:143.0,bereit,1,Attrappe,rotctld: RPRT -1 then ok;"));
    }

    /// Eine alte Stellung wird als alt gemeldet. Eine Nadel, die eine
    /// veraltete Richtung zeigt, ohne das zu sagen, ist schlimmer als eine,
    /// die nichts zeigt (so steht es im Kopf von RotorController.h).
    void alteStellungWirdAlsAltGemeldet()
    {
        RadioModel model;
        RotorAttrappe rot;
        rot.m_frisch = false;
        model.setRotor(&rot);

        TciServer server(&model);
        QWebSocket client;
        QVERIFY(aufbauen(server, client, false));
        client.sendTextMessage(QStringLiteral("rotor:;"));
        QVERIFY(warteAuf(QStringLiteral("rotor_ist:")));
        QVERIFY2(ersteMit(QStringLiteral("rotor_ist:")).endsWith(QStringLiteral(",0,Attrappe,;")),
                 qPrintable(ersteMit(QStringLiteral("rotor_ist:"))));
    }


    /// Jeder Zustand hat seinen eigenen Namen -- und zwar den, den die
    /// Gegenseite erwartet.
    ///
    /// Vorher stand hier eine Nummer, dieses Feld wurde von KEINEM
    /// Pruefpunkt angesehen, und `handfunke/rotor.js` fuehrte dieselbe
    /// Zaehlung ein zweites Mal. Wer einen Zustand in die Mitte der
    /// Aufzaehlung einfuegt, verschiebt alles darueber: unter der Scheibe
    /// am Telefon stand dann "DREHT", wenn der Rotor einen Fehler meldet.
    /// Am anderen Ende haengt ein Mast.
    void dieBrueckeDarfNichtDrehen();
    void ohneDenKopfeintragDrehtLoopbackWeiter();

    void jederZustandHatSeinenNamen()
    {
        const QVector<QPair<RotorController::State, QString>> paare = {
            { RotorController::State::Disconnected, QStringLiteral("getrennt") },
            { RotorController::State::Connecting,   QStringLiteral("verbindet") },
            { RotorController::State::Idle,         QStringLiteral("bereit") },
            { RotorController::State::Moving,       QStringLiteral("dreht") },
            { RotorController::State::Error,        QStringLiteral("fehler") },
        };
        for (const auto& [zustand, name] : paare) {
            m_antworten.clear();
            RadioModel model;
            RotorAttrappe rot;
            rot.m_state = zustand;
            model.setRotor(&rot);

            TciServer server(&model);
            QWebSocket client;
            QVERIFY2(aufbauen(server, client, false), qPrintable(name));
            client.sendTextMessage(QStringLiteral("rotor:;"));
            QVERIFY2(warteAuf(QStringLiteral("rotor_ist:")), qPrintable(name));
            const QStringList f = ersteMit(QStringLiteral("rotor_ist:"))
                                      .mid(QStringLiteral("rotor_ist:").size())
                                      .chopped(1).split(QLatin1Char(','));
            QCOMPARE(f.size(), 5);
            QCOMPARE(f.at(1), name);
        }
    }

    /// DER Punkt: ab Werk wird aus dem Netz NICHT gedreht.
    void drehenIstAbWerkGesperrtUndSagtEs()
    {
        RadioModel model;
        RotorAttrappe rot;
        model.setRotor(&rot);

        TciServer server(&model);
        QWebSocket client;
        QVERIFY(aufbauen(server, client, /*drehenFrei=*/false));

        client.sendTextMessage(QStringLiteral("rotor_to:270;"));
        QVERIFY2(warteAuf(QStringLiteral("rotor_err:")),
                 "Ein abgelehnter Rotorbefehl blieb stumm");
        QVERIFY2(rot.m_ziele.isEmpty(), "Trotz Ablehnung wurde gedreht");

        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("rotor_stop:;"));
        QVERIFY(warteAuf(QStringLiteral("rotor_err:")));
        QCOMPARE(rot.m_haltRufe, 0);
    }

    /// Freigegeben dreht er — und zwar dorthin, wo er hinsoll.
    void freigegebenDrehtErWirklich()
    {
        RadioModel model;
        RotorAttrappe rot;
        model.setRotor(&rot);

        TciServer server(&model);
        QWebSocket client;
        QVERIFY(aufbauen(server, client, /*drehenFrei=*/true));

        client.sendTextMessage(QStringLiteral("rotor_to:270;"));
        QVERIFY(warteAuf(QStringLiteral("rotor_ok:")));
        QCOMPARE(rot.m_ziele.size(), 1);
        QCOMPARE(rot.m_ziele.first(), 270.0);

        // 360 ist Nord, nicht ein Fehler.
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("rotor_to:360;"));
        QVERIFY(warteAuf(QStringLiteral("rotor_ok:")));
        QCOMPARE(rot.m_ziele.size(), 2);
        QCOMPARE(rot.m_ziele.last(), 0.0);

        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("rotor_stop:;"));
        QVERIFY(warteAuf(QStringLiteral("rotor_ok:")));
        QCOMPARE(rot.m_haltRufe, 1);
    }

    /// Eine unbrauchbare Peilung dreht NICHT nach Norden.
    void unbrauchbarePeilungDrehtNichtNachNorden()
    {
        RadioModel model;
        RotorAttrappe rot;
        model.setRotor(&rot);

        TciServer server(&model);
        QWebSocket client;
        QVERIFY(aufbauen(server, client, /*drehenFrei=*/true));

        for (const QString& unfug : {QStringLiteral(""), QStringLiteral("abc"),
                                     QStringLiteral("nan"), QStringLiteral("-5"),
                                     QStringLiteral("361")}) {
            m_antworten.clear();
            client.sendTextMessage(QStringLiteral("rotor_to:%1;").arg(unfug));
            QVERIFY2(warteAuf(QStringLiteral("rotor_err:")), qPrintable(unfug));
        }
        QVERIFY2(rot.m_ziele.isEmpty(),
                 "Eine unbrauchbare Peilung hat den Rotor bewegt");
    }

    /// Ohne Anmeldung passiert NICHTS — auch keine Antwort.
    void ohneAnmeldungKeinRotor()
    {
        RadioModel model;
        RotorAttrappe rot;
        model.setRotor(&rot);

        TciServer server(&model);
        QWebSocket client;
        QVERIFY(aufbauen(server, client, true, /*anmelden=*/false));

        client.sendTextMessage(QStringLiteral("rotor:;"));
        client.sendTextMessage(QStringLiteral("rotor_to:90;"));
        QTest::qWait(600);
        QVERIFY2(m_antworten.isEmpty(), qPrintable(m_antworten.join(QLatin1Char(' '))));
        QVERIFY(rot.m_ziele.isEmpty());
    }

    /// Der eigene Locator fuer den Globus der App (2026-12-09): derselbe
    /// Schluessel wie HOME auf der Kugel am Mac, gross geschrieben; leer,
    /// wenn keiner gesetzt ist -- nie ein erfundener.
    void eigenerLocatorFuerDenGlobus()
    {
        auto& s = AppSettings::instance();
        s.setValue(QStringLiteral("StationGridSquare"), QStringLiteral("jn67ma"));
        RadioModel model;
        TciServer server(&model);
        QWebSocket client;
        QVERIFY(aufbauen(server, client, false));
        client.sendTextMessage(QStringLiteral("station_grid:;"));
        QVERIFY(warteAuf(QStringLiteral("station_grid:")));
        QCOMPARE(ersteMit(QStringLiteral("station_grid:")), QStringLiteral("station_grid:JN67MA;"));
        m_antworten.clear();
        s.setValue(QStringLiteral("StationGridSquare"), QString());
        client.sendTextMessage(QStringLiteral("station_grid:;"));
        QVERIFY(warteAuf(QStringLiteral("station_grid:")));
        QCOMPARE(ersteMit(QStringLiteral("station_grid:")), QStringLiteral("station_grid:;"));
    }

    /// Die App setzt den eigenen Locator wie „Your locator…" (2026-12-11):
    /// gueltig geht durch (an das Ziel, sonst in den Schluessel), Unsinn nicht.
    void eigenerLocatorLaesstSichSetzen()
    {
        AppSettings& s = AppSettings::instance();
        s.setValue(QStringLiteral("StationGridSquare"), QStringLiteral("JN67MA"));
        RadioModel model;
        TciServer server(&model);
        QStringList ziel;
        QWebSocket client;
        QVERIFY(aufbauen(server, client, false));

        client.sendTextMessage(QStringLiteral("station_grid:jn78;"));
        QVERIFY(warteAuf(QStringLiteral("station_grid:")));
        QCOMPARE(ersteMit(QStringLiteral("station_grid:")), QStringLiteral("station_grid:JN78;"));

        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("station_grid:XX99ZZ1;"));
        QVERIFY(warteAuf(QStringLiteral("station_grid:")));
        QCOMPARE(ersteMit(QStringLiteral("station_grid:")), QStringLiteral("station_grid:JN78;"));

        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("station_grid:9z;"));
        QVERIFY(warteAuf(QStringLiteral("station_grid:")));
        QCOMPARE(ersteMit(QStringLiteral("station_grid:")), QStringLiteral("station_grid:JN78;"));

        // Mit Ziel (MainWindow: das Rotor/Log-Panel) geht er dorthin.
        server.setEigenerLocatorZiel([&ziel, &s](const QString& g) {
            ziel << g; s.setValue(QStringLiteral("StationGridSquare"), g);
        });
        m_antworten.clear();
        client.sendTextMessage(QStringLiteral("station_grid:io91wm;"));
        QVERIFY(warteAuf(QStringLiteral("station_grid:")));
        QCOMPARE(ziel, QStringList{QStringLiteral("IO91WM")});
        QCOMPARE(ersteMit(QStringLiteral("station_grid:")), QStringLiteral("station_grid:IO91WM;"));
        s.setValue(QStringLiteral("StationGridSquare"), QString());
    }

    /// "Kein Rotor da" ist eine andere Auskunft als "er steht auf 0 Grad".
    void ohneRotorKommtEinFehlerKeineNull()
    {
        RadioModel model;                 // kein Rotor angemeldet
        TciServer server(&model);
        QWebSocket client;
        QVERIFY(aufbauen(server, client, true));

        client.sendTextMessage(QStringLiteral("rotor:;"));
        QVERIFY(warteAuf(QStringLiteral("rotor_err:")));
        QVERIFY(ersteMit(QStringLiteral("rotor_ist:")).isEmpty());
    }
};

// ── Die Bruecke gilt als Netz (2026-10-07) ──────────────────────────────────
//
// `handfunke/tci-bruecke.py` nimmt die Verbindung des Telefons im WLAN an und
// baut eine EIGENE nach 127.0.0.1 auf. Fuer Longpath kam damit jeder Client
// der App aus Loopback -- und Loopback ist in TciServer das Vertrauen selbst.
// Also lief genau der Fall, fuer den die Freigaben gebaut wurden, an ihnen
// vorbei: `TciAllowRemoteRotor=False` schuetzte nicht, solange die Bruecke
// lief, und das fuer jedes Geraet im Heimnetz.
//
// Diese beiden Pruefpunkte gehoeren zusammen. Der erste zeigt, dass der
// Kopfeintrag die Sperre greifen laesst; der zweite, dass eine Sitzung OHNE
// ihn unveraendert weiterlaeuft -- WSJT-X, N1MM und jeder andere Logger auf
// demselben Rechner kennen kein `auth:` und sollen es nicht lernen muessen.
void TestTciRotor::dieBrueckeDarfNichtDrehen()
{
    RadioModel model;
    RotorAttrappe rot;
    model.setRotor(&rot);

    AppSettings::instance().setValue(QStringLiteral("TciAllowRemoteRotor"),
                                     QStringLiteral("False"));
    TciServer server(&model);
    // KEIN setTreatAllClientsAsRemoteForTest: das hier ist eine echte
    // Loopback-Sitzung, so wie die Bruecke sie aufbaut.
    QVERIFY(server.start(0));

    QWebSocket client;
    connect(&client, &QWebSocket::textMessageReceived, this,
            [this](const QString& m) {
                if (m.startsWith(QStringLiteral("rotor"))) { m_antworten << m; }
            });

    QNetworkRequest anfrage{
        QUrl(QStringLiteral("ws://127.0.0.1:%1").arg(server.port()))};
    anfrage.setRawHeader("X-Longpath-Weitergeleitet", "172.30.30.77");
    QSignalSpy verbunden(&client, &QWebSocket::connected);
    client.open(anfrage);
    QVERIFY2(verbunden.wait(2000), "nicht verbunden");

    client.sendTextMessage(QStringLiteral("rotor_to:120;"));
    QVERIFY2(warteAuf(QStringLiteral("rotor_err:")), "keine Antwort");
    QCOMPARE(ersteMit(QStringLiteral("rotor_err:")),
             QStringLiteral("rotor_err:nicht freigegeben;"));
    // Und, der Punkt: nichts hat sich gedreht.
    QVERIFY2(rot.m_ziele.isEmpty(), "der Rotor wurde trotzdem gedreht");
}

void TestTciRotor::ohneDenKopfeintragDrehtLoopbackWeiter()
{
    RadioModel model;
    RotorAttrappe rot;
    model.setRotor(&rot);

    AppSettings::instance().setValue(QStringLiteral("TciAllowRemoteRotor"),
                                     QStringLiteral("False"));
    TciServer server(&model);
    QVERIFY(server.start(0));

    QWebSocket client;
    connect(&client, &QWebSocket::textMessageReceived, this,
            [this](const QString& m) {
                if (m.startsWith(QStringLiteral("rotor"))) { m_antworten << m; }
            });

    QSignalSpy verbunden(&client, &QWebSocket::connected);
    client.open(QUrl(QStringLiteral("ws://127.0.0.1:%1").arg(server.port())));
    QVERIFY2(verbunden.wait(2000), "nicht verbunden");

    client.sendTextMessage(QStringLiteral("rotor_to:120;"));
    QVERIFY2(warteAuf(QStringLiteral("rotor_ok:")), "Loopback wurde gesperrt");
    QCOMPARE(rot.m_ziele.size(), 1);
    QCOMPARE(rot.m_ziele.first(), 120.0);
}

QTEST_MAIN(TestTciRotor)
#include "tst_tci_rotor.moc"

#else   // HAVE_WEBSOCKETS

#include <QtTest>
class TestTciRotor : public QObject { Q_OBJECT };

QTEST_MAIN(TestTciRotor)
#include "tst_tci_rotor.moc"

#endif
