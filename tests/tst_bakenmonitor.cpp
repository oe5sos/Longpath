// =================================================================
// tests/tst_bakenmonitor.cpp  (Longpath)
// =================================================================
//
// Der Ablauf des Bakenmonitors mit gestellter Uhr und einem
// nachgebildeten Empfaenger: er „sendet" die Baken nach dem Plan auf der
// Frequenz, die der Monitor gerade eingestellt hat.
//
// =================================================================
// Modification history (Longpath):
//   2026-12-08 — Original fuer Longpath von Martin Fischer (OE5SOS),
//                 KI-gestuetzt ueber Anthropic Claude.
// =================================================================

#include <QtTest/QtTest>

#include "core/Bakenmonitor.h"
#include "core/Bakenplan.h"
#include "BakenNachbildung.h"

#include <QDateTime>
#include <QSignalSpy>
#include <QTimeZone>

#include <cmath>
#include <numbers>
#include <random>

using namespace Longpath;
using Longpath::Pruefung::Nachbildung;
using Longpath::Pruefung::zeit;
using Befund = Bakenmessung::Befund;
using Ohne = Bakenmonitor::OhneGrund;

namespace {

struct Stand {
    qint64 uhr{zeit(12, 0, 0)};
    Nachbildung empfang;
    Bakenmonitor monitor;

    Stand()
    {
        empfang.uhr = &uhr;
        monitor.setUhr([this] { return uhr; });
        monitor.setEmpfang(&empfang);
        monitor.setImHintergrund(false);   // Ergebnis sofort, ohne Faden
    }
    void laufe(qint64 ms)
    {
        const qint64 ende = uhr + ms;
        while (uhr < ende) {
            uhr += Bakenmonitor::kTaktMs;
            monitor.tick();
        }
    }
    int bake(const char* call) const { return Bakenplan::indexVon(QString::fromLatin1(call)); }
};

} // namespace

class TstBakenmonitor : public QObject {
    Q_OBJECT

private slots:
    void misstDieBakenDerReiheNach();
    void bandfolgeReihumUndFest();
    void beimSendenNichtUmstimmenUndNichtMessen();
    void mittenImSlotGestartetZaehltNicht();
    void stoppenStelltZurueck();
    void ohneTonKeineAussage();
    void tonLueckeVerschiebtNichtsDanach();
    void startAblehnen();
    void empfaengerVerlorenBeendet();
    void rechnetImHintergrund();
    void verschwindetWaehrendDerRechnung();
};

void TstBakenmonitor::misstDieBakenDerReiheNach()
{
    Stand s;
    s.empfang.hoerbar = {{"OH2B", 25.0}, {"4X6TU", 12.0}, {"W6WX", 0.0}};
    QVERIFY(s.monitor.starte());
    QCOMPARE(s.monitor.band(), 0);
    // Ein Zyklus plus Auswertezeit des letzten Slots.
    s.laufe(180000 + 1500);

    const auto& v = s.monitor.verlauf();
    QCOMPARE(v.size(), 18);
    for (int i = 0; i < 18; ++i) {
        QCOMPARE(v[i].bake, i);   // auf 14,100 sendet im Platz i die Bake i
        QCOMPARE(v[i].band, 0);
        QCOMPARE(v[i].grund, Ohne::Keiner);
    }
    int gehoert = 0;
    for (const auto& m : v) {
        const QString call = QString::fromLatin1(Bakenplan::baken()[size_t(m.bake)].call);
        QVERIFY2((m.ergebnis.befund == Befund::Gehoert) == s.empfang.hoerbar.contains(call),
                 qPrintable(call));
        gehoert += m.ergebnis.befund == Befund::Gehoert ? 1 : 0;
    }
    QCOMPARE(gehoert, 3);
    QCOMPARE(s.monitor.letzte(s.bake("OH2B"), 0)->ergebnis.striche, 4);
    QVERIFY(s.monitor.letzte(s.bake("4X6TU"), 0)->ergebnis.striche >= 2);
    QVERIFY(s.monitor.letzte(s.bake("W6WX"), 0)->ergebnis.striche >= 1);
    QVERIFY(s.monitor.letzte(s.bake("W6WX"), 0)->ergebnis.striche < 3);
    QVERIFY(s.monitor.letzte(s.bake("OH2B"), 1) == nullptr);
}

void TstBakenmonitor::bandfolgeReihumUndFest()
{
    Stand s;
    s.empfang.hoerbar = {{"OH2B", 20.0}};
    QVERIFY(s.monitor.starte());
    s.laufe(180000 * 5 + 1500);
    QCOMPARE(s.empfang.gestimmt.size(), 6);   // 20 17 15 12 10 20
    for (int i = 0; i < 6; ++i) {
        QCOMPARE(s.empfang.gestimmt[i].second, Bakenplan::kFrequenzHz[size_t(i % 5)]);
        // genau auf der Zyklusgrenze
        QVERIFY(s.empfang.gestimmt[i].first - zeit(12, 0, 0) - i * 180000
                <= Bakenmonitor::kTaktMs);
    }
    // Nach 15 Minuten ist OH2B auf jedem Band einmal gehoert worden.
    for (int band = 0; band < Bakenplan::kBaender; ++band) {
        const auto* m = s.monitor.letzte(s.bake("OH2B"), band);
        QVERIFY(m != nullptr);
        QCOMPARE(m->ergebnis.befund, Befund::Gehoert);
    }

    s.monitor.setBandWahl(3);
    QCOMPARE(s.empfang.gestimmt.last().second, 24930000.0);
    const int vorher = s.empfang.gestimmt.size();
    s.laufe(180000 * 2);
    QCOMPARE(s.empfang.gestimmt.size(), vorher);
    QCOMPARE(s.monitor.band(), 3);
}

void TstBakenmonitor::beimSendenNichtUmstimmenUndNichtMessen()
{
    Stand s;
    s.empfang.hoerbar = {{"OH2B", 20.0}, {"CS3B", 20.0}};
    QVERIFY(s.monitor.starte());
    s.laufe(130000 + 2000);       // Platz 13 (OH2B) laeuft gerade
    s.empfang.tx = true;
    s.laufe(3000);
    s.empfang.tx = false;
    s.laufe(20000);
    const auto* oh = s.monitor.letzte(s.bake("OH2B"), 0);
    QVERIFY(oh != nullptr);
    QCOMPARE(oh->grund, Ohne::Gesendet);
    QCOMPARE(oh->ergebnis.befund, Befund::OhneDaten);
    QCOMPARE(s.monitor.letzte(s.bake("CS3B"), 0)->ergebnis.befund, Befund::Gehoert);

    // Ueber die Zyklusgrenze hinweg gesendet: kein Umstimmen waehrend
    // gesendet wird, erst danach.
    Stand t;
    QVERIFY(t.monitor.starte());
    t.laufe(175000);
    t.empfang.tx = true;
    t.laufe(12000);
    QCOMPARE(t.empfang.gestimmt.size(), 1);
    t.empfang.tx = false;
    t.laufe(20000);
    QCOMPARE(t.empfang.gestimmt.size(), 2);
    QCOMPARE(t.empfang.gestimmt.last().second, 18110000.0);
    for (const auto& [wann, hz] : t.empfang.gestimmt) {
        QVERIFY(wann < zeit(12, 0, 0) + 175000 || wann >= zeit(12, 0, 0) + 187000);
    }
}

void TstBakenmonitor::mittenImSlotGestartetZaehltNicht()
{
    Stand s;
    s.uhr = zeit(12, 0, 4);
    s.empfang.hoerbar = {{"4U1UN", 25.0}, {"VE8AT", 25.0}};
    QVERIFY(s.monitor.starte());
    s.laufe(30000);
    QCOMPARE(s.monitor.letzte(s.bake("4U1UN"), 0)->grund, Ohne::Angefangen);
    QCOMPARE(s.monitor.letzte(s.bake("VE8AT"), 0)->ergebnis.befund, Befund::Gehoert);
}

void TstBakenmonitor::stoppenStelltZurueck()
{
    Stand s;
    QVERIFY(s.monitor.starte());
    s.laufe(15000);
    s.monitor.stoppe();
    s.monitor.stoppe();
    QCOMPARE(s.empfang.endeAnzahl, 1);
    QCOMPARE(s.monitor.band(), -1);
    const int vorher = s.empfang.gestimmt.size();
    s.laufe(400000);
    QCOMPARE(s.empfang.gestimmt.size(), vorher);

    // Auch wenn der Monitor einfach verschwindet.
    Nachbildung n;
    qint64 uhr = zeit(12, 0, 0);
    n.uhr = &uhr;
    {
        Bakenmonitor m;
        m.setUhr([&uhr] { return uhr; });
        m.setEmpfang(&n);
        QVERIFY(m.starte());
    }
    QCOMPARE(n.endeAnzahl, 1);
}

void TstBakenmonitor::ohneTonKeineAussage()
{
    Stand s;
    s.empfang.stumm = true;
    QVERIFY(s.monitor.starte());
    s.laufe(35000);
    QVERIFY(!s.monitor.verlauf().isEmpty());
    for (const auto& m : s.monitor.verlauf()) {
        QCOMPARE(m.ergebnis.befund, Befund::OhneDaten);
        QCOMPARE(m.grund, Ohne::KeinTon);
    }
}

void TstBakenmonitor::tonLueckeVerschiebtNichtsDanach()
{
    Stand s;
    s.empfang.hoerbar = {{"W6WX", 20.0}, {"KH6RS", 20.0}, {"ZL6B", 20.0}};
    QVERIFY(s.monitor.starte());
    s.laufe(22000);                 // Platz 2 (W6WX) laeuft
    s.empfang.stumm = true;
    s.laufe(5000);                  // 5 s Strom weg
    s.empfang.stumm = false;
    s.laufe(30000);
    QCOMPARE(s.monitor.letzte(s.bake("W6WX"), 0)->ergebnis.befund, Befund::OhneDaten);
    const auto* kh = s.monitor.letzte(s.bake("KH6RS"), 0);
    QCOMPARE(kh->ergebnis.befund, Befund::Gehoert);
    // Die Laufzeit stimmt noch: nichts ist um die Luecke verrutscht.
    QVERIFY2(std::abs(kh->ergebnis.versatzMs - s.empfang.laufzeitMs) <= 120,
             qPrintable(QString::number(kh->ergebnis.versatzMs)));
    QCOMPARE(s.monitor.letzte(s.bake("ZL6B"), 0)->ergebnis.befund, Befund::Gehoert);
}

void TstBakenmonitor::startAblehnen()
{
    Stand s;
    s.empfang.tx = true;
    QString warum;
    QVERIFY(!s.monitor.starte(&warum));
    QCOMPARE(s.empfang.beginnAnzahl, 0);
    s.empfang.tx = false;
    s.empfang.nimmtNicht = true;
    QVERIFY(!s.monitor.starte(&warum));
    QCOMPARE(warum, QStringLiteral("belegt"));
    QVERIFY(s.empfang.gestimmt.isEmpty());
}

void TstBakenmonitor::empfaengerVerlorenBeendet()
{
    Stand s;
    QVERIFY(s.monitor.starte());
    QSignalSpy abbruch(&s.monitor, &Bakenmonitor::abgebrochen);
    s.laufe(5000);
    s.empfang.verloren = QStringLiteral("weg");
    s.laufe(1000);
    QVERIFY(!s.monitor.laeuft());
    QCOMPARE(abbruch.size(), 1);
    QCOMPARE(abbruch.first().first().toString(), QStringLiteral("weg"));
    QCOMPARE(s.empfang.endeAnzahl, 1);
}

void TstBakenmonitor::rechnetImHintergrund()
{
    Stand s;
    s.monitor.setImHintergrund(true);
    s.empfang.hoerbar = {{"4U1UN", 25.0}, {"VE8AT", 25.0}};
    QSignalSpy gemessen(&s.monitor, &Bakenmonitor::gemessen);
    QVERIFY(s.monitor.starte());
    s.laufe(22000);
    // Zwei Slots sind abgeschickt; ihre Ergebnisse kommen erst ueber die
    // Ereignisschleife.
    QCOMPARE(gemessen.size(), 0);
    QTRY_COMPARE_WITH_TIMEOUT(gemessen.size(), 2, 30000);
    const auto* m = s.monitor.letzte(s.bake("VE8AT"), 0);
    QVERIFY(m != nullptr);
    QCOMPARE(m->ergebnis.befund, Befund::Gehoert);
    QCOMPARE(m->grund, Ohne::Keiner);
}

void TstBakenmonitor::verschwindetWaehrendDerRechnung()
{
    Nachbildung n;
    qint64 uhr = zeit(12, 0, 0);
    n.uhr = &uhr;
    {
        Bakenmonitor m;
        m.setUhr([&uhr] { return uhr; });
        m.setEmpfang(&n);
        QVERIFY(m.starte());
        for (int i = 0; i < 12000 / Bakenmonitor::kTaktMs; ++i) {
            uhr += Bakenmonitor::kTaktMs;
            m.tick();
        }
    }   // Zerstoeren wartet auf den Faden; nichts greift ins Leere.
    QCoreApplication::processEvents();
    QCOMPARE(n.endeAnzahl, 1);
}

QTEST_GUILESS_MAIN(TstBakenmonitor)
#include "tst_bakenmonitor.moc"
