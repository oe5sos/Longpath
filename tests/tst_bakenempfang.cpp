// =================================================================
// tests/tst_bakenempfang.cpp  (Longpath)
// =================================================================
// no-port-check: Longpath-eigen.
//
// Die Empfaenger des Bakenmonitors ohne Geraet: Belegen, Abstimmen,
// Ton, Freigeben -- und was passiert, wenn FT8 dazwischenkommt.
//
// =================================================================
// Modification history (Longpath):
//   2026-12-08 — Original fuer Longpath von Martin Fischer (OE5SOS),
//                 KI-gestuetzt ueber Anthropic Claude.
// =================================================================

#include <QtTest/QtTest>

#include "core/BakenEmpfangZweit.h"

#include <QDateTime>
#include <QTimeZone>

#include <cmath>
#include <numbers>
#include <random>

using namespace Longpath;

namespace {

// Ein Geraet mit einem zweiten Empfaenger, nachgebildet.
struct Geraet {
    bool da{true};
    bool tx{false};
    double wunsch{0.0};
    AudioTapRing* ring{nullptr};
    QVector<double> befehle;
    int abgriffe{0};

    BakenZweitZugang zugang()
    {
        BakenZweitZugang z;
        z.kann = [this] { return da; };
        z.wunschHz = [this] { return wunsch; };
        z.setze = [this](double hz) {
            befehle.append(hz);
            wunsch = hz;
            return true;
        };
        z.abgriff = [this](AudioTapRing* r) { ring = r; ++abgriffe; };
        z.sendet = [this] { return tx; };
        return z;
    }
};

} // namespace

class TstBakenempfang : public QObject {
    Q_OBJECT

private slots:
    void ohneZweitenEmpfaengerNicht();
    void wennFt8IhnHatNicht();
    void stimmtUnterDemTraegerUndGibtFrei();
    void tonIstDerLinkeKanal();
    void uebernahmeBeendetUndFasstNichtsAn();
    void ablehnungBeendet();
    void trennungBeendet();
    void ganzerWegMitMonitor();
};

void TstBakenempfang::ohneZweitenEmpfaengerNicht()
{
    Geraet g;
    g.da = false;
    BakenEmpfangZweit e(g.zugang());
    QString warum;
    QVERIFY(!e.beginne(&warum));
    QVERIFY(!warum.isEmpty());
    e.beende();
    QCOMPARE(g.abgriffe, 0);
    QVERIFY(g.befehle.isEmpty());
}

void TstBakenempfang::wennFt8IhnHatNicht()
{
    Geraet g;
    g.wunsch = 28074000.0;
    {
        BakenEmpfangZweit e(g.zugang());
        QString warum;
        QVERIFY(!e.beginne(&warum));
        QVERIFY(warum.contains("FT8"));
    }
    QCOMPARE(g.wunsch, 28074000.0);
    QCOMPARE(g.abgriffe, 0);
}

void TstBakenempfang::stimmtUnterDemTraegerUndGibtFrei()
{
    Geraet g;
    BakenEmpfangZweit e(g.zugang());
    QVERIFY(e.beginne(nullptr));
    QVERIFY(g.ring != nullptr);
    e.stimme(14100000.0);
    e.stimme(18110000.0);
    QCOMPARE(g.befehle, (QVector<double>{14098500.0, 18108500.0}));
    QVERIFY(e.abbruchGrund().isEmpty());
    e.beende();
    e.beende();
    QCOMPARE(g.befehle.size(), 3);
    QCOMPARE(g.befehle.last(), 0.0);
    QVERIFY(g.ring == nullptr);
    QCOMPARE(g.abgriffe, 2);
}

void TstBakenempfang::tonIstDerLinkeKanal()
{
    Geraet g;
    BakenEmpfangZweit e(g.zugang());
    QVERIFY(e.beginne(nullptr));
    const float stereo[] = {0.1f, 0.9f, 0.2f, 0.8f, 0.3f, 0.7f, 0.4f};
    g.ring->write(stereo, 7);
    float mono[10]{};
    QCOMPARE(e.liesTon(mono, 2), 2);
    QCOMPARE(mono[0], 0.1f);
    QCOMPARE(mono[1], 0.2f);
    QCOMPARE(e.liesTon(mono, 10), 1);
    QCOMPARE(mono[0], 0.3f);
    QCOMPARE(e.liesTon(mono, 10), 0);
}

void TstBakenempfang::uebernahmeBeendetUndFasstNichtsAn()
{
    Geraet g;
    {
        BakenEmpfangZweit e(g.zugang());
        QVERIFY(e.beginne(nullptr));
        e.stimme(14100000.0);
        // FT8 nimmt die zweite Scheibe: eigener Ring, eigenes Band.
        AudioTapRing ft8(1024);
        g.ring = &ft8;
        g.wunsch = 28074000.0;
        QVERIFY(!e.abbruchGrund().isEmpty());
        e.stimme(18110000.0);                 // darf nichts mehr stellen
        e.beende();
        QCOMPARE(g.ring, &ft8);
    }
    QCOMPARE(g.wunsch, 28074000.0);
    QCOMPARE(g.befehle.size(), 1);
    QCOMPARE(g.abgriffe, 1);
}

void TstBakenempfang::ablehnungBeendet()
{
    Geraet g;
    BakenEmpfangZweit e(g.zugang());
    QVERIFY(e.beginne(nullptr));
    e.stimme(14100000.0);
    g.wunsch = 0.0;                            // das Geraet hat verweigert
    QVERIFY(e.abbruchGrund().contains("refused"));
    e.beende();
    QVERIFY(g.ring == nullptr);
}

void TstBakenempfang::trennungBeendet()
{
    Geraet g;
    BakenEmpfangZweit e(g.zugang());
    QVERIFY(e.beginne(nullptr));
    e.stimme(14100000.0);
    g.da = false;
    QVERIFY(!e.abbruchGrund().isEmpty());
    const int vorher = g.befehle.size();
    e.beende();
    QCOMPARE(g.befehle.size(), vorher);        // an ein totes Geraet nichts
    QVERIFY(g.ring == nullptr);
}

void TstBakenempfang::ganzerWegMitMonitor()
{
    // Monitor + zweiter Empfaenger + nachgebildeter Ton bei 1500 Hz.
    Geraet g;
    BakenEmpfangZweit empfang(g.zugang());
    qint64 uhr = QDateTime(QDate(2026, 12, 8), QTime(12, 0), QTimeZone::UTC)
                     .toMSecsSinceEpoch();
    Bakenmonitor monitor;
    monitor.setUhr([&uhr] { return uhr; });
    monitor.setEmpfang(&empfang);
    monitor.setImHintergrund(false);
    monitor.setBandWahl(0);
    QVERIFY(monitor.starte());

    const qint64 slot1 = 10000;                // VE8AT auf 14,100
    const qint64 start = uhr;
    std::mt19937 zufall(3);
    std::normal_distribution<float> rauschen(0.0f, 0.1f);
    const double n500 = 0.01 * 500.0 / 24000.0;
    const double a = std::sqrt(2.0 * n500 * std::pow(10.0, 25.0 / 10.0));
    qint64 probe = 0;
    std::vector<float> stueck;
    while (uhr - start < 23000) {
        uhr += Bakenmonitor::kTaktMs;
        stueck.clear();
        for (; probe < (uhr - start) * 48; ++probe) {
            const qint64 ms = probe / 48 - 250 - slot1;   // 250 ms Laufzeit
            bool unten = false;
            double stufe = 1.0;
            for (const Bakenplan::Taste& t : Bakenplan::rufzeichenElemente("VE8AT")) {
                unten = unten || (ms >= t.vonMs && ms < t.bisMs);
            }
            const auto striche = Bakenplan::striche("VE8AT");
            for (int k = 0; k < Bakenplan::kStriche; ++k) {
                if (ms >= striche[size_t(k)].vonMs && ms < striche[size_t(k)].bisMs) {
                    unten = true;
                    stufe = std::pow(10.0, -0.5 * k);
                }
            }
            float v = rauschen(zufall);
            if (unten) {
                v += static_cast<float>(a * stufe * std::sin(
                    2.0 * std::numbers::pi * 1500.0 * (probe % 48000) / 48000.0));
            }
            stueck.push_back(v);
            stueck.push_back(v);
        }
        g.ring->write(stueck.data(), static_cast<int>(stueck.size()));
        monitor.tick();
    }
    const int ve8 = Bakenplan::indexVon("VE8AT");
    const auto* m = monitor.letzte(ve8, 0);
    QVERIFY(m != nullptr);
    QCOMPARE(m->ergebnis.befund, Bakenmessung::Befund::Gehoert);
    QCOMPARE(m->ergebnis.striche, 4);
    QVERIFY(std::abs(m->ergebnis.tonHz - 1500.0) <= 8.0);
    monitor.stoppe();
    QCOMPARE(g.wunsch, 0.0);
    QVERIFY(g.ring == nullptr);
}

QTEST_GUILESS_MAIN(TstBakenempfang)
#include "tst_bakenempfang.moc"
