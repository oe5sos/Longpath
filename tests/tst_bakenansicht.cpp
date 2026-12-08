// =================================================================
// tests/tst_bakenansicht.cpp  (Longpath)
// =================================================================
// no-port-check: Longpath-eigen.
//
// Die Abschaltliste (ohne Netz) und die Daten fuer die Anzeige.
//
// =================================================================
// Modification history (Longpath):
//   2026-12-08 — Original fuer Longpath von Martin Fischer (OE5SOS),
//                 KI-gestuetzt ueber Anthropic Claude.
// =================================================================

#include <QtTest/QtTest>

#include "BakenNachbildung.h"
#include "core/AppSettings.h"
#include "core/BakenAnsicht.h"
#include "core/BakenStatus.h"

#include <QSignalSpy>

using namespace Longpath;
using Longpath::Pruefung::Nachbildung;
using Longpath::Pruefung::zeit;
using Bakenansicht::Zustand;

namespace {

QByteArray liste(const QStringList& aus)
{
    QByteArray csv = "2026-12-07 18:00 UTC\n";
    for (const Bakenplan::Bake& b : Bakenplan::baken()) {
        csv += b.call;
        csv += aus.contains(QString::fromLatin1(b.call)) ? ",OFF,1\r\n" : ",ON,0\r\n";
    }
    return csv;
}

// Der Netzabruf, nachgebildet: zaehlt und antwortet erst auf Zuruf.
struct Netz {
    int anfragen{0};
    QUrl url;
    std::function<void(const HttpAntwort&)> fertig;

    HttpAbruf abruf()
    {
        return [this](const QUrl& u, std::function<void(const HttpAntwort&)> f) {
            ++anfragen;
            url = u;
            fertig = std::move(f);
        };
    }
    void antworte(const QByteArray& body, int status = 200,
                  const QString& fehler = QString())
    {
        fertig(HttpAntwort{status, body, fehler});
    }
};

void vergisGemerktes()
{
    AppSettings::instance().setValue("BakenAus", QString());
    AppSettings::instance().setValue("BakenAusStand", QString());
}

} // namespace

class TstBakenansicht : public QObject {
    Q_OBJECT

private slots:
    void listeWirdGeholtUndGemerkt();
    void unsinnZaehltNicht();
    void zustaendeUndReihenfolge();
};

void TstBakenansicht::listeWirdGeholtUndGemerkt()
{
    vergisGemerktes();
    QDateTime uhr(QDate(2026, 12, 8), QTime(12, 0), QTimeZone::UTC);
    Netz netz;
    BakenStatus s(netz.abruf());
    s.setUhr([&uhr] { return uhr; });
    QSignalSpy spy(&s, &BakenStatus::geaendert);
    QVERIFY(s.aus().isEmpty());
    QVERIFY(!s.stand().isValid());

    s.holeWennAlt();
    s.holeWennAlt();                                  // schon unterwegs
    QCOMPARE(netz.anfragen, 1);
    QCOMPARE(netz.url, BakenStatus::quelle());
    netz.antworte(liste({"4U1UN", "VR2B"}));
    QCOMPARE(s.aus(), (QSet<QString>{"4U1UN", "VR2B"}));
    QCOMPARE(spy.count(), 1);

    uhr = uhr.addSecs(11 * 3600);
    s.holeWennAlt();
    QCOMPARE(netz.anfragen, 1);                       // noch frisch
    uhr = uhr.addSecs(2 * 3600);
    s.holeWennAlt();
    QCOMPARE(netz.anfragen, 2);

    // Naechster Start: der gemerkte Stand ist da, ohne Netz.
    Netz still;
    BakenStatus neu(still.abruf());
    QCOMPARE(neu.aus(), (QSet<QString>{"4U1UN", "VR2B"}));
    QVERIFY(neu.stand().isValid());
}

void TstBakenansicht::unsinnZaehltNicht()
{
    vergisGemerktes();
    Netz netz;
    BakenStatus s(netz.abruf());
    s.holeWennAlt();
    netz.antworte(liste({"YV5B"}));
    const QDateTime stand = s.stand();
    s.setUhr([stand] { return stand.addDays(1); });

    s.holeWennAlt();
    netz.antworte("<html><body>Not found 4U1UN,OFF</body></html>");
    s.holeWennAlt();
    netz.antworte(liste({}), 503);
    s.holeWennAlt();
    netz.antworte(QByteArray(), 0, "Host not found");
    QCOMPARE(netz.anfragen, 4);
    QCOMPARE(s.aus(), (QSet<QString>{"YV5B"}));
    QCOMPARE(s.stand(), stand);
}

void TstBakenansicht::zustaendeUndReihenfolge()
{
    // Band 20 m ab 12:00:00: 4U1UN, VE8AT, W6WX, dann KH6RS.
    qint64 uhr = zeit(12, 0, 0);
    Nachbildung empfang;
    empfang.uhr = &uhr;
    empfang.hoerbar.insert("VE8AT", 25.0);
    empfang.hoerbar.insert("W6WX", 8.0);
    Bakenmonitor monitor;
    monitor.setUhr([&uhr] { return uhr; });
    monitor.setEmpfang(&empfang);
    monitor.setImHintergrund(false);
    monitor.setBandWahl(0);
    QVERIFY(monitor.starte());
    while (uhr < zeit(12, 0, 33)) {
        uhr += Bakenmonitor::kTaktMs;
        monitor.tick();
    }

    const QVector<Bakenansicht::Zeile> z =
        Bakenansicht::baue(monitor, "JN67VV", {"4U1UN"}, uhr);
    QCOMPARE(z.size(), Bakenplan::kBaken);
    const int un = Bakenplan::indexVon("4U1UN");
    const int ve8 = Bakenplan::indexVon("VE8AT");
    const int w6 = Bakenplan::indexVon("W6WX");
    const int kh6 = Bakenplan::indexVon("KH6RS");

    QCOMPARE(z[un].band[0].zustand, Zustand::Aus);
    QCOMPARE(z[ve8].band[0].zustand, Zustand::Gehoert);
    QCOMPARE(z[ve8].band[0].striche, 4);
    QCOMPARE(z[ve8].band[0].alterMs, uhr - zeit(12, 0, 10));
    QCOMPARE(z[w6].band[0].zustand, Zustand::Gehoert);
    QVERIFY(z[w6].band[0].striche >= 1 && z[w6].band[0].striche < 4);
    QCOMPARE(z[kh6].band[0].zustand, Zustand::Offen);
    QVERIFY(z[kh6].band[0].jetzt);
    QVERIFY(!z[ve8].band[0].jetzt);
    QCOMPARE(z[ve8].band[1].zustand, Zustand::Offen);
    QCOMPARE(z[ve8].band[1].alterMs, qint64(-1));
    QCOMPARE(z[un].band[1].zustand, Zustand::Aus);

    // Von Oberoesterreich: San Francisco liegt nordwestlich, rund 9500 km.
    QVERIFY(z[w6].peilung > 300.0 && z[w6].peilung < 345.0);
    QVERIFY(z[w6].km > 8500.0 && z[w6].km < 10500.0);

    const QVector<int> reihe = Bakenansicht::nachStaerke(z, 0);
    QCOMPARE(reihe.size(), Bakenplan::kBaken);
    QCOMPARE(reihe.at(0), ve8);
    QCOMPARE(reihe.at(1), w6);
    QCOMPARE(reihe.last(), un);

    // Eine gehoerte Bake bleibt gehoert, auch wenn die Liste sie abschaltet.
    // Ohne Locator keine Peilung.
    const QVector<Bakenansicht::Zeile> o =
        Bakenansicht::baue(monitor, QString(), {"VE8AT"}, uhr);
    QCOMPARE(o[ve8].band[0].zustand, Zustand::Gehoert);
    QVERIFY(o[ve8].aus);
    QCOMPARE(o[w6].peilung, -1.0);
    QCOMPARE(o[w6].km, -1.0);
    monitor.stoppe();
}

QTEST_GUILESS_MAIN(TstBakenansicht)
#include "tst_bakenansicht.moc"
