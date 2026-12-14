// =================================================================
// tests/tst_bakenfenster.cpp  (Longpath)
// =================================================================
// no-port-check: Longpath-eigen.
//
// Das Fenster des Bakenmonitors, ueber seine Knoepfe bedient: starten,
// messen, sehen, beenden -- und der alte Zustand ist wieder da.
//
// Bilder zum Ansehen (kein Teil der Pruefung):
//   QT_SCALE_FACTOR=2 LONGPATH_GRAB_DIR=<Ordner> [LONGPATH_WELTBILD=<jpg>]
//
// =================================================================
// Modification history (Longpath):
//   2026-12-08 — Original fuer Longpath von Martin Fischer (OE5SOS),
//                 KI-gestuetzt ueber Anthropic Claude.
// =================================================================

#include <QtTest/QtTest>

#include "BakenNachbildung.h"
#include "FensterFrist.h"

#include "core/AppSettings.h"
#include "core/ConnectionState.h"
#include "core/HpsdrModel.h"
#include "core/P1RadioConnection.h"
#include "core/WdspTypes.h"
#include "gui/BakenFenster.h"
#include "gui/MainWindow.h"
#include "gui/widgets/BakenAnzeige.h"
#include "gui/widgets/WorldTexture.h"
#include "models/RadioModel.h"
#include "models/SliceModel.h"

#include <QAction>
#include <QPushButton>
#include <QThread>

using namespace Longpath;
using Longpath::Pruefung::Nachbildung;
using Longpath::Pruefung::zeit;

namespace {

class VerbundenP1 final : public P1RadioConnection {
public:
    VerbundenP1() { setState(ConnectionState::Connected); }
};

// Ein Fenster mit nachgebildetem Empfang und eigener Uhr.
struct Stand {
    qint64 uhr{zeit(12, 0, 0)};
    Nachbildung* empfang{nullptr};          // gehoert dem Fenster
    QHash<QString, double> hoerbar;
    bool nimmtNicht{false};
    std::unique_ptr<BakenFenster> f;

    Stand()
    {
        f = std::make_unique<BakenFenster>(nullptr);
        f->setUhr([this] { return uhr; });
        f->monitor().setImHintergrund(false);
        f->setEmpfangFabrik([this]() -> std::unique_ptr<BakenEmpfang> {
            auto e = std::make_unique<Nachbildung>();
            e->uhr = &uhr;
            e->hoerbar = hoerbar;
            e->nimmtNicht = nimmtNicht;
            empfang = e.get();
            return e;
        });
    }
    void zeige(int breite, int hoehe)
    {
        f->resize(breite, hoehe);
        f->show();
        QCoreApplication::processEvents();
    }
    void laufe(int ms)
    {
        for (int t = 0; t < ms; t += Bakenmonitor::kTaktMs) {
            uhr += Bakenmonitor::kTaktMs;
            f->monitor().tick();
        }
        f->aktualisiere();
        // Zeichnen, damit Liste und Karte sagen koennen, was sie zeigen.
        f->grab();
    }
};

// Alles Sichtbare liegt ganz im Fenster.
QString ragtHinaus(const QWidget& fenster)
{
    for (QWidget* w : fenster.findChildren<QWidget*>()) {
        if (!w->isVisible() || w->isWindow()) { continue; }
        const QRect r(w->mapTo(&fenster, QPoint(0, 0)), w->size());
        if (!fenster.rect().contains(r)) {
            return QStringLiteral("%1 %2,%3 %4x%5")
                .arg(QString::fromLatin1(w->metaObject()->className()))
                .arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height());
        }
    }
    return QString();
}

} // namespace

class TstBakenfenster : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void init();

    void startMisstZeigtUndStoppt();
    void schliessenUndEscBeenden();
    void versteckenLaesstLaufen();
    void abgelehntZeigtDenGrund();
    void verlorenZeigtDenGrund();
    void bandPillenWerdenGemerkt();
    void schmalUndBreitOhneHinausragen();
    void listeZaehltStattAbzuschneiden();
    void eigeneScheibeStehtDanachWieVorher();
    void menueOeffnetUndHauptfensterBeendet();
    void bilder();
};

void TstBakenfenster::initTestCase()
{
    QVERIFY(QStandardPaths::isTestModeEnabled());
}

void TstBakenfenster::init()
{
    AppSettings::instance().clear();
    AppSettings::instance().setValue(QStringLiteral("StationGridSquare"),
                                     QStringLiteral("JN67VV"));
}

void TstBakenfenster::startMisstZeigtUndStoppt()
{
    Stand s;
    // 12:00:00 auf 20 m: 4U1UN, VE8AT, W6WX, KH6RS, ZL6B, VK6RBP.
    s.hoerbar = {{QStringLiteral("VE8AT"), 30.0}, {QStringLiteral("W6WX"), 14.0}};
    s.zeige(940, 640);
    QCOMPARE(s.f->startKnopf()->text(), QStringLiteral("Start"));
    QVERIFY(!s.f->monitor().laeuft());

    QTest::mouseClick(s.f->startKnopf(), Qt::LeftButton);
    QVERIFY(s.f->monitor().laeuft());
    QCOMPARE(s.f->startKnopf()->text(), QStringLiteral("Stop"));
    QVERIFY(s.f->startKnopf()->isChecked());

    s.laufe(62000);
    QCOMPARE(s.f->liste()->zeilenForTest(),
             (QStringList{QStringLiteral("VE8AT"), QStringLiteral("W6WX")}));
    const QString fuss = s.f->liste()->fussForTest().join(QLatin1Char('\n'));
    QVERIFY2(fuss.contains(QStringLiteral("Not heard")), qPrintable(fuss));
    QVERIFY2(fuss.contains(QStringLiteral("KH6RS")), qPrintable(fuss));
    QVERIFY(s.f->karte()->beschriftetForTest().contains(QStringLiteral("VE8AT")));
    QVERIFY2(s.f->standText().startsWith(QStringLiteral("20 m · ")),
             qPrintable(s.f->standText()));

    QTest::mouseClick(s.f->startKnopf(), Qt::LeftButton);
    QVERIFY(!s.f->monitor().laeuft());
    QCOMPARE(s.empfang->endeAnzahl, 1);
    QCOMPARE(s.f->startKnopf()->text(), QStringLiteral("Start"));
    QVERIFY(!s.f->startKnopf()->isChecked());
    QVERIFY(s.f->standText().isEmpty());
    // Die Werte bleiben stehen.
    s.f->grab();
    QCOMPARE(s.f->liste()->zeilenForTest().size(), 2);
}

void TstBakenfenster::schliessenUndEscBeenden()
{
    Stand s;
    s.zeige(940, 640);
    s.f->startKnopf()->click();
    QVERIFY(s.f->monitor().laeuft());
    s.f->close();
    QVERIFY(!s.f->monitor().laeuft());
    QCOMPARE(s.empfang->endeAnzahl, 1);

    s.zeige(940, 640);
    s.f->startKnopf()->click();
    QVERIFY(s.f->monitor().laeuft());
    QTest::keyClick(s.f.get(), Qt::Key_Escape);
    QVERIFY(!s.f->isVisible());
    QVERIFY(!s.f->monitor().laeuft());
    QCOMPARE(s.empfang->endeAnzahl, 1);
}

void TstBakenfenster::versteckenLaesstLaufen()
{
    Stand s;
    s.zeige(940, 640);
    s.f->startKnopf()->click();
    s.f->hide();
    QVERIFY(s.f->monitor().laeuft());
    QCOMPARE(s.empfang->endeAnzahl, 0);
}

void TstBakenfenster::abgelehntZeigtDenGrund()
{
    Stand s;
    s.nimmtNicht = true;
    s.zeige(940, 640);
    s.f->startKnopf()->click();
    QVERIFY(!s.f->monitor().laeuft());
    QCOMPARE(s.f->meldung(), QStringLiteral("belegt"));
    QVERIFY(!s.f->startKnopf()->isChecked());

    s.nimmtNicht = false;
    s.f->startKnopf()->click();
    QVERIFY(s.f->monitor().laeuft());
    QVERIFY(s.f->meldung().isEmpty());
}

void TstBakenfenster::verlorenZeigtDenGrund()
{
    Stand s;
    s.zeige(940, 640);
    s.f->startKnopf()->click();
    s.empfang->verloren = QStringLiteral("Slice A was retuned");
    s.laufe(100);
    QVERIFY(!s.f->monitor().laeuft());
    QCOMPARE(s.f->meldung(), QStringLiteral("Stopped: Slice A was retuned"));
    QCOMPARE(s.f->startKnopf()->text(), QStringLiteral("Start"));
}

void TstBakenfenster::bandPillenWerdenGemerkt()
{
    {
        Stand s;
        s.zeige(940, 640);
        QVERIFY(s.f->bandKnopf(0)->isChecked());               // Auto
        s.f->bandKnopf(2)->click();                            // 17 m
        QCOMPARE(s.f->monitor().bandWahl(), 1);
        QVERIFY(s.f->bandKnopf(2)->isChecked());
        QVERIFY(!s.f->bandKnopf(0)->isChecked());
        // Eine zweite Beruehrung waehlt nicht ab.
        s.f->bandKnopf(2)->click();
        QVERIFY(s.f->bandKnopf(2)->isChecked());
    }
    Stand s;
    s.zeige(940, 640);
    QCOMPARE(s.f->monitor().bandWahl(), 1);
    s.f->startKnopf()->click();
    QCOMPARE(s.empfang->gestimmt.last().second, Bakenplan::kFrequenzHz[1]);
    s.f->bandKnopf(0)->click();
    QCOMPARE(s.f->monitor().bandWahl(), int(Bakenmonitor::kReihum));
}

void TstBakenfenster::schmalUndBreitOhneHinausragen()
{
    Stand s;
    s.hoerbar = {{QStringLiteral("VE8AT"), 30.0}};
    s.zeige(940, 640);
    s.f->startKnopf()->click();
    s.laufe(22000);
    for (const QSize& groesse : {QSize(940, 640), QSize(380, 690), QSize(340, 540),
                                 QSize(759, 600), QSize(760, 600), QSize(1400, 900)}) {
        s.zeige(groesse.width(), groesse.height());
        s.laufe(100);
        QCOMPARE(s.f->width(), groesse.width());
        QCOMPARE(s.f->breit(), groesse.width() >= BakenFenster::kBreitAb);
        const QRect karte = s.f->karte()->geometry();
        const QRect liste = s.f->liste()->geometry();
        if (s.f->breit()) {
            QVERIFY(liste.left() > karte.right());
        } else {
            QVERIFY(liste.top() > karte.bottom());
        }
        const QString wo = ragtHinaus(*s.f);
        QVERIFY2(wo.isEmpty(), qPrintable(QStringLiteral("%1x%2: %3")
                                              .arg(groesse.width()).arg(groesse.height())
                                              .arg(wo)));
        // Nichts ueberlappt in den Bedienzeilen.
        const QList<QWidget*> oben = {s.f->startKnopf(), s.f->bandKnopf(0),
                                      s.f->bandKnopf(5)};
        for (int i = 0; i < oben.size(); ++i) {
            for (int j = i + 1; j < oben.size(); ++j) {
                const QRect a(oben[i]->mapTo(s.f.get(), QPoint()), oben[i]->size());
                const QRect b(oben[j]->mapTo(s.f.get(), QPoint()), oben[j]->size());
                QVERIFY(!a.intersects(b));
            }
        }
    }
}

void TstBakenfenster::listeZaehltStattAbzuschneiden()
{
    QVector<Bakenansicht::Zeile> zeilen(Bakenplan::kBaken);
    for (int i = 0; i < Bakenplan::kBaken; ++i) {
        zeilen[i].bake = i;
        zeilen[i].call = QString::fromLatin1(Bakenplan::baken()[size_t(i)].call);
        zeilen[i].band[0].zustand = Bakenansicht::Zustand::Gehoert;
        zeilen[i].band[0].striche = 2;
        zeilen[i].band[0].snrDb = float(30 - i);
        zeilen[i].band[0].alterMs = 1000;
    }
    BakenListe liste;
    liste.setStand(zeilen, 0);
    liste.resize(360, 640);
    liste.grab();
    QCOMPARE(liste.zeilenForTest().size(), Bakenplan::kBaken);
    QCOMPARE(liste.weitereForTest(), 0);

    liste.resize(300, 200);
    liste.grab();
    QVERIFY(liste.zeilenForTest().size() >= 1);
    QVERIFY(liste.zeilenForTest().size() < Bakenplan::kBaken);
    QCOMPARE(liste.zeilenForTest().size() + liste.weitereForTest(), int(Bakenplan::kBaken));
    // Die letzte Zeile samt „+ N weaker" liegt noch im Feld.
    QVERIFY(20 + 23 * liste.zeilenForTest().size() + 20 <= liste.height());
}

// Der ganze Weg mit dem echten Empfang der eigenen Scheibe, ohne Geraet.
void TstBakenfenster::eigeneScheibeStehtDanachWieVorher()
{
    VerbundenP1 verbindung;
    verbindung.setBoardForTest(HPSDRHW::HermesII);
    RadioModel m;
    m.configureStreamPool(5, 5, 192000);
    m.injectConnectionForTest(&verbindung);
    m.addSlice();
    m.setActiveSlice(0);
    SliceModel* scheibe = m.activeSlice();
    QVERIFY(scheibe != nullptr);
    scheibe->setDspMode(DSPMode::LSB);
    scheibe->setFrequency(7123000.0);
    scheibe->setFilter(-2700, -200);

    BakenFenster f(&m);
    f.resize(940, 640);
    f.show();
    QCOMPARE(f.empfaengerText(), QStringLiteral("Receiver: Slice A"));

    f.startKnopf()->click();
    QVERIFY2(f.monitor().laeuft(), qPrintable(f.meldung()));
    QCOMPARE(scheibe->dspMode(), DSPMode::USB);
    QCOMPARE(scheibe->frequency(), Bakenplan::kFrequenzHz[0] - 1500.0);

    f.close();
    QVERIFY(!f.monitor().laeuft());
    QCOMPARE(scheibe->dspMode(), DSPMode::LSB);
    QCOMPARE(scheibe->frequency(), 7123000.0);
    QCOMPARE(scheibe->filterLow(), -2700);
    QCOMPARE(scheibe->filterHigh(), -200);
    m.injectConnectionForTest(nullptr);
}

void TstBakenfenster::menueOeffnetUndHauptfensterBeendet()
{
    auto mw = std::make_unique<MainWindow>();
    mw->resize(1400, 900);
    mw->show();
    QVERIFY(QTest::qWaitForWindowExposed(mw.get(), kFensterFrist));

    QAction* aktion = mw->findChild<QAction*>(QStringLiteral("actBeaconMonitor"));
    QVERIFY(aktion != nullptr);
    aktion->trigger();
    auto* f = mw->findChild<BakenFenster*>();
    QVERIFY(f != nullptr);
    QVERIFY(f->isVisible());
    aktion->trigger();
    QCOMPARE(mw->findChildren<BakenFenster*>().size(), 1);

    qint64 uhr = zeit(12, 0, 0);
    Nachbildung* empfang = nullptr;
    int beendet = 0;
    f->setUhr([&uhr] { return uhr; });
    f->setEmpfangFabrik([&]() -> std::unique_ptr<BakenEmpfang> {
        auto e = std::make_unique<Nachbildung>();
        e->uhr = &uhr;
        empfang = e.get();
        return e;
    });
    f->startKnopf()->click();
    QVERIFY(f->monitor().laeuft());

    // Beendet werden muss VOR dem Abbau (letztes Speichern, Trennen), nicht
    // erst, wenn das Hauptfenster am Ende seine Dialoge zumacht. Messbar am
    // Spektrum-Faden, den closeEvent() dazwischen anhaelt.
    auto* faden = mw->findChild<QThread*>(QStringLiteral("SpectrumThread"));
    QVERIFY(faden != nullptr && faden->isRunning());
    bool vorDemAbbau = false;
    QObject::connect(&f->monitor(), &Bakenmonitor::zustandGeaendert, f, [&] {
        if (!f->monitor().laeuft()) {
            ++beendet;
            vorDemAbbau = faden->isRunning();
        }
    });

    mw->close();
    QCoreApplication::processEvents();
    QCOMPARE(beendet, 1);
    QCOMPARE(empfang->endeAnzahl, 1);
    QVERIFY(vorDemAbbau);
}

void TstBakenfenster::bilder()
{
    const QString ziel = qEnvironmentVariable("LONGPATH_GRAB_DIR");
    if (ziel.isEmpty()) { QSKIP("LONGPATH_GRAB_DIR nicht gesetzt"); }
    const QString welt = qEnvironmentVariable("LONGPATH_WELTBILD");
    if (!welt.isEmpty()) { QVERIFY(WorldTexture::setPath(welt)); }
    AppSettings::instance().setValue(QStringLiteral("BakenAus"),
                                     QStringLiteral("4U1UN,5Z4B,VR2B,YV5B"));
    AppSettings::instance().setValue(QStringLiteral("BakenAusStand"),
                                     QDateTime::currentDateTimeUtc().toString(Qt::ISODate));

    const QHash<QString, double> viel = {
        {"OH2B", 31}, {"4X6TU", 26}, {"CS3B", 24}, {"RR9O", 17}, {"ZS6DN", 15},
        {"4S7B", 11}, {"LU4AA", 9}, {"JA2IGY", 6}, {"VE8AT", 5}, {"W6WX", 20}};
    const struct { const char* name; QHash<QString, double> hoerbar; int ms; } faelle[] = {
        // Kurz vor Ende des ersten Durchgangs auf 20 m.
        {"viel", viel, 179500},
        {"wenig", {{"OH2B", 12}, {"CS3B", 5}}, 179500},
        {"nichts", {}, 45000},
    };
    for (const auto& fall : faelle) {
        Stand s;
        s.hoerbar = fall.hoerbar;
        s.zeige(940, 640);
        s.f->bandKnopf(0)->click();
        s.f->startKnopf()->click();
        s.laufe(fall.ms);
        QVERIFY(s.f->grab().save(QStringLiteral("%1/breit-%2.png").arg(ziel, fall.name)));
        s.zeige(380, 690);
        s.laufe(100);
        QVERIFY(s.f->grab().save(QStringLiteral("%1/schmal-%2.png").arg(ziel, fall.name)));
    }
    Stand s;
    s.zeige(940, 640);
    QVERIFY(s.f->grab().save(ziel + QStringLiteral("/breit-vor-start.png")));
}

QTEST_MAIN(TstBakenfenster)
#include "tst_bakenfenster.moc"
