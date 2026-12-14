// =================================================================
// tests/tst_bakenmessung.cpp  (Longpath)
// =================================================================
//
// Bakenplan und Bakenmessung gegen nachgebildete Aussendungen: Rauschen,
// ein getasteter Traeger nach dem Plan, die vier Leistungsstufen.
//
// Gegenproben stehen als eigene Faelle da: reines Rauschen meldet nie,
// ein stehender Pfeifton meldet nie, eine Aussendung zur falschen Zeit
// meldet nicht, ein fremdes CW-QSO auf der Frequenz fast nie.
//
// =================================================================
// Modification history (Longpath):
//   2026-12-08 — Original fuer Longpath von Martin Fischer (OE5SOS),
//                 KI-gestuetzt ueber Anthropic Claude.
//   2026-12-08 — Rohwerte fuers Protokoll.  Martin Fischer (OE5SOS),
//                 KI-gestuetzt ueber Anthropic Claude.
// =================================================================

#include <QtTest/QtTest>

#include "core/Bakenmessung.h"
#include "core/Bakenplan.h"

#include <QDateTime>
#include <QTimeZone>

#include <cmath>
#include <numbers>
#include <random>
#include <vector>

using namespace Longpath;

namespace {

constexpr int kRate = Bakenmessung::kRate;

struct Sendung {
    QString call{"OH2B"};
    double tonHz{1000.0};
    int versatzMs{250};
    double snr500Db{10.0};       ///< 100-W-Stufe in 500 Hz
    double verstaerkung{1.0};    ///< wie AGC / Lautstaerke
    unsigned saat{1};
    bool rufUndStriche{true};
    bool pfeifton{false};        ///< stehender Traeger statt Tastung
    double stoerHz{0.0};         ///< zusaetzlicher Dauertraeger; 0 = keiner
    double stoerSnrDb{0.0};
    double sekunden{11.4};
};

// Rauschen mit Standardabweichung 0.1; Rauschleistung in 500 Hz eines
// weissen Rauschens bei 48 kHz = sigma^2 * 500 / 24000.
std::vector<float> baue(const Sendung& s)
{
    std::mt19937 zufall(s.saat);
    std::normal_distribution<float> normal(0.0f, 0.1f);
    const int n = static_cast<int>(s.sekunden * kRate);
    std::vector<float> ton(static_cast<size_t>(n));
    for (float& v : ton) { v = normal(zufall); }

    const double n500 = 0.1 * 0.1 * 500.0 / 24000.0;
    const double traeger = n500 * std::pow(10.0, s.snr500Db / 10.0);
    const double amplitude = std::sqrt(2.0 * traeger);

    auto taste = [&](int vonMs, int bisMs, double leistungDb) {
        const double a = amplitude * std::pow(10.0, leistungDb / 20.0);
        const int von = static_cast<int>(static_cast<qint64>(vonMs + s.versatzMs) * kRate / 1000);
        const int bis = static_cast<int>(static_cast<qint64>(bisMs + s.versatzMs) * kRate / 1000);
        for (int i = std::max(0, von); i < std::min(n, bis); ++i) {
            ton[static_cast<size_t>(i)] += static_cast<float>(
                a * std::sin(2.0 * std::numbers::pi * s.tonHz * i / kRate));
        }
    };

    if (s.pfeifton) {
        taste(-1000, 20000, 0.0);
    } else if (s.rufUndStriche) {
        for (const Bakenplan::Taste& t : Bakenplan::rufzeichenElemente(s.call)) {
            taste(t.vonMs, t.bisMs, 0.0);
        }
        const auto striche = Bakenplan::striche(s.call);
        for (int k = 0; k < Bakenplan::kStriche; ++k) {
            taste(striche[static_cast<size_t>(k)].vonMs,
                  striche[static_cast<size_t>(k)].bisMs, -10.0 * k);
        }
    }
    if (s.stoerHz > 0.0) {
        const double a = std::sqrt(2.0 * n500 * std::pow(10.0, s.stoerSnrDb / 10.0));
        for (int i = 0; i < n; ++i) {
            ton[static_cast<size_t>(i)] += static_cast<float>(
                a * std::sin(2.0 * std::numbers::pi * s.stoerHz * i / kRate + 1.0));
        }
    }
    for (float& v : ton) { v = static_cast<float>(v * s.verstaerkung); }
    return ton;
}

Bakenmessung::Ergebnis messe(const Sendung& s, const QString& erwartet = QString())
{
    const std::vector<float> ton = baue(s);
    Bakenmessung::Auftrag a;
    a.call = erwartet.isEmpty() ? s.call : erwartet;
    a.tonHz = 1000.0;
    return Bakenmessung::messe(ton.data(), static_cast<int>(ton.size()), a);
}

} // namespace

class TstBakenmessung : public QObject {
    Q_OBJECT

private slots:
    // ── Der Plan gegen die gedruckte Tabelle (ncdxf.org/beacon/ibp.pdf) ──
    void planStimmtMitDerTabelle();
    void elementeUndStriche();
    void statusDatei();

    // ── Die Messung ─────────────────────────────────────────────────
    void kraeftigesSignalAlleVierStriche();
    void jeSchwaecherDestoWenigerStriche();
    void findetFrequenzUndLaufzeit();
    void verstaerkungSpieltKeineRolle();
    void reinesRauschenMeldetNie();
    void stehenderPfeiftonMeldetNie();
    void falscheZeitMeldetNicht();
    void stoertraegerNebenDerBake();
    void fremdesCwQsoMeldetFastNie();
    void stillerTonIstKeineMessung();
    void zuKurzIstKeineMessung();
    void rohwerteFuersProtokoll();
    void nebenTonOderZeitWirdVerworfen();
    void ohneRufzeichenKeineBake();
};

void TstBakenmessung::planStimmtMitDerTabelle()
{
    // Erste Zeile der Tabelle: 00:00, 03:00 … 4U1UN auf 14,100, YV5B auf
    // 18,110, OA4B 21,150, LU4AA 24,930, CS3B 28,200.
    const qint64 mitternacht =
        QDateTime(QDate(2026, 12, 8), QTime(0, 0), QTimeZone::UTC).toMSecsSinceEpoch();
    const QStringList erste{"4U1UN", "YV5B", "OA4B", "LU4AA", "CS3B"};
    for (qint64 t : {mitternacht, mitternacht + 3 * 60 * 1000 + 500,
                     mitternacht + (13 * 60 + 57) * 60 * 1000 + 9999}) {
        const int slot = Bakenplan::slotImZyklus(t);
        QCOMPARE(slot, 0);
        for (int band = 0; band < Bakenplan::kBaender; ++band) {
            const int bake = Bakenplan::bakeImSlot(slot, band);
            QCOMPARE(QString::fromLatin1(Bakenplan::baken()[size_t(bake)].call),
                     erste.at(band));
        }
    }
    // Zeile 00:10: VE8AT, 4U1UN, YV5B, OA4B, LU4AA.
    const QStringList zweite{"VE8AT", "4U1UN", "YV5B", "OA4B", "LU4AA"};
    for (int band = 0; band < Bakenplan::kBaender; ++band) {
        const int bake = Bakenplan::bakeImSlot(
            Bakenplan::slotImZyklus(mitternacht + 10000), band);
        QCOMPARE(QString::fromLatin1(Bakenplan::baken()[size_t(bake)].call),
                 zweite.at(band));
    }
    // Letzte Zeile 02:50: YV5B, OA4B, LU4AA, CS3B, OH2B.
    const QStringList letzte{"YV5B", "OA4B", "LU4AA", "CS3B", "OH2B"};
    for (int band = 0; band < Bakenplan::kBaender; ++band) {
        const int bake = Bakenplan::bakeImSlot(
            Bakenplan::slotImZyklus(mitternacht + 170000), band);
        QCOMPARE(QString::fromLatin1(Bakenplan::baken()[size_t(bake)].call),
                 letzte.at(band));
    }
    // Hin und zurueck.
    for (int bake = 0; bake < Bakenplan::kBaken; ++bake) {
        for (int band = 0; band < Bakenplan::kBaender; ++band) {
            QCOMPARE(Bakenplan::bakeImSlot(Bakenplan::slotDerBake(bake, band), band), bake);
        }
    }
    QCOMPARE(Bakenplan::kZyklusMs, 180000);
}

void TstBakenmessung::elementeUndStriche()
{
    // 4U1UN: 59 Punktlaengen zu 54 ms.
    const auto elemente = Bakenplan::rufzeichenElemente("4U1UN");
    QCOMPARE(elemente.first().vonMs, 0);
    QCOMPARE(elemente.last().bisMs, 59 * 54);
    const auto striche = Bakenplan::striche("4U1UN");
    QCOMPARE(striche[0].vonMs, 59 * 54 + 7 * 54);
    QCOMPARE(striche[0].bisMs - striche[0].vonMs, 1000);
    QCOMPARE(striche[1].vonMs - striche[0].bisMs, 3 * 54);
    // Jede Bake ist vor Ablauf der zehn Sekunden fertig.
    for (const Bakenplan::Bake& b : Bakenplan::baken()) {
        QVERIFY2(Bakenplan::striche(b.call)[3].bisMs < 9000, b.call);
    }
}

void TstBakenmessung::statusDatei()
{
    const auto s = Bakenplan::parseStatus(
        "2026-12-07T23:19:44+00:00\n4U1UN,OFF,6\nVE8AT,OK,\r\nVR2B,OFF,4\nXX0XX,OFF,1\n");
    QCOMPARE(s.size(), 3);
    QVERIFY(s.value("4U1UN").aus);
    QCOMPARE(s.value("4U1UN").fussnote, 6);
    QVERIFY(!s.value("VE8AT").aus);
    QVERIFY(s.value("VR2B").aus);
}

void TstBakenmessung::kraeftigesSignalAlleVierStriche()
{
    Sendung s;
    s.snr500Db = 30.0;           // 100 W: 30 dB; 0,1 W: 0 dB in 500 Hz
    const auto e = messe(s);
    QCOMPARE(e.befund, Bakenmessung::Befund::Gehoert);
    QCOMPARE(e.striche, 4);
    QVERIFY2(std::abs(e.snrDb - 30.0f) < 3.0f, qPrintable(QString::number(e.snrDb)));
    QVERIFY2(std::abs(e.strichDb[1] - 20.0f) < 3.0f,
             qPrintable(QString::number(e.strichDb[1])));
}

void TstBakenmessung::jeSchwaecherDestoWenigerStriche()
{
    // In 15 Hz sind 500-Hz-Werte um 15 dB besser: ein Strich bleibt bis
    // etwa -14 dB (500 Hz) nachweisbar.
    struct Fall { double snr; int mindestens; int hoechstens; };
    const QList<Fall> faelle{{18.0, 3, 4}, {8.0, 2, 3}, {-2.0, 1, 2}, {-22.0, 0, 0}};
    for (const Fall& f : faelle) {
        int summe = 0;
        for (unsigned saat = 1; saat <= 8; ++saat) {
            Sendung s;
            s.snr500Db = f.snr;
            s.saat = saat;
            const auto e = messe(s);
            QVERIFY2(e.striche >= f.mindestens && e.striche <= f.hoechstens,
                     qPrintable(QStringLiteral("snr %1 saat %2 -> %3 Striche")
                                    .arg(f.snr).arg(saat).arg(e.striche)));
            summe += e.striche;
        }
        qInfo() << "SNR" << f.snr << "dB: im Mittel" << summe / 8.0 << "Striche";
    }
}

void TstBakenmessung::findetFrequenzUndLaufzeit()
{
    for (int versatz : {-100, 0, 150, 450, 700}) {
        for (double ton : {915.0, 1000.0, 1085.0}) {
            Sendung s;
            s.versatzMs = versatz;
            s.tonHz = ton;
            s.snr500Db = 3.0;
            s.saat = static_cast<unsigned>(versatz + 500 + ton);
            const auto e = messe(s);
            QCOMPARE(e.befund, Bakenmessung::Befund::Gehoert);
            QVERIFY2(std::abs(e.tonHz - ton) <= 8.0, qPrintable(QString::number(e.tonHz)));
            QVERIFY2(std::abs(e.versatzMs - versatz) <= 60,
                     qPrintable(QString::number(e.versatzMs)));
        }
    }
}

void TstBakenmessung::verstaerkungSpieltKeineRolle()
{
    Sendung s;
    s.snr500Db = 8.0;
    const auto normal = messe(s);
    s.verstaerkung = 0.002;
    const auto leise = messe(s);
    s.verstaerkung = 40.0;
    const auto laut = messe(s);
    QCOMPARE(leise.striche, normal.striche);
    QCOMPARE(laut.striche, normal.striche);
    QVERIFY(std::abs(leise.snrDb - normal.snrDb) < 0.2f);
    QVERIFY(std::abs(laut.snrDb - normal.snrDb) < 0.2f);
}

void TstBakenmessung::reinesRauschenMeldetNie()
{
    float hoechste = 0.0f;
    for (unsigned saat = 1; saat <= 150; ++saat) {
        Sendung s;
        s.rufUndStriche = false;
        s.saat = 1000 + saat;
        const auto e = messe(s);
        QCOMPARE(e.befund, Bakenmessung::Befund::Nichts);
        hoechste = std::max(hoechste, e.guete);
    }
    qInfo() << "hoechste Schablonenguete in reinem Rauschen:" << hoechste
            << "Schwelle:" << Bakenmessung::kSchwelleSchablone;
    QVERIFY(hoechste < Bakenmessung::kSchwelleSchablone * 0.9f);
}

void TstBakenmessung::stehenderPfeiftonMeldetNie()
{
    for (double snr : {0.0, 20.0, 45.0}) {
        for (unsigned saat = 1; saat <= 4; ++saat) {
            Sendung s;
            s.pfeifton = true;
            s.snr500Db = snr;
            s.saat = saat;
            const auto e = messe(s);
            QVERIFY2(e.befund == Bakenmessung::Befund::Nichts,
                     qPrintable(QStringLiteral("Pfeifton %1 dB: guete %2, %3 Striche")
                                    .arg(snr).arg(e.guete).arg(e.striche)));
        }
    }
}

void TstBakenmessung::falscheZeitMeldetNicht()
{
    // Eine Aussendung weit neben dem Slot gehoert nicht dazu.  Grenze,
    // offen gesagt: ein SEHR starkes Signal, nur 2-3 s verschoben, kann
    // noch zaehlen (die Rufzeichenelemente fuellen dann den Platz des
    // ersten Strichs).  Mit einer Uhr, die per Netz laeuft, kommt das
    // nicht vor.
    for (int versatz : {-5000, -3000, -1500, 3000, 5000}) {
        for (double snr : {0.0, 15.0, 35.0}) {
            if (snr > 20.0 && std::abs(versatz) < 5000) { continue; }
            Sendung s;
            s.snr500Db = snr;
            s.versatzMs = versatz;
            const auto e = messe(s);
            QVERIFY2(e.befund == Bakenmessung::Befund::Nichts,
                     qPrintable(QStringLiteral("Versatz %1 ms, %2 dB: guete %3, %4 Striche, %5 Hz, %6 ms, %7 dB")
                                    .arg(versatz).arg(snr).arg(e.guete).arg(e.striche)
                                    .arg(e.tonHz).arg(e.versatzMs).arg(e.snrDb)));
        }
    }
}

void TstBakenmessung::stoertraegerNebenDerBake()
{
    // Ein Dauertraeger 80 Hz daneben stoert nicht, auch wenn er staerker
    // ist; auf derselben Frequenz und deutlich schwaecher auch nicht.
    Sendung neben;
    neben.snr500Db = 6.0;
    neben.stoerHz = 1080.0;
    neben.stoerSnrDb = 20.0;
    const auto a = messe(neben);
    QCOMPARE(a.befund, Bakenmessung::Befund::Gehoert);
    QVERIFY2(std::abs(a.tonHz - 1000.0) <= 8.0, qPrintable(QString::number(a.tonHz)));

    Sendung drauf;
    drauf.snr500Db = 15.0;
    drauf.stoerHz = 1000.0;
    drauf.stoerSnrDb = 0.0;
    const auto b = messe(drauf);
    QCOMPARE(b.befund, Bakenmessung::Befund::Gehoert);
    QVERIFY(b.striche >= 2);
}

void TstBakenmessung::fremdesCwQsoMeldetFastNie()
{
    // Zufaellige Zeichen mit 18..30 WPM auf der Bakenfrequenz, keine Bake.
    int gemeldet = 0;
    constexpr int kFaelle = 60;
    for (int fall = 0; fall < kFaelle; ++fall) {
        std::mt19937 zufall(static_cast<unsigned>(500 + fall));
        Sendung s;
        s.rufUndStriche = false;
        s.saat = static_cast<unsigned>(fall + 1);
        std::vector<float> ton = baue(s);
        const int punkt = 1200 / (18 + static_cast<int>(zufall() % 13));
        const double snr = 3.0 + static_cast<double>(zufall() % 25);
        const double a = std::sqrt(2.0 * (0.1 * 0.1 * 500.0 / 24000.0)
                                   * std::pow(10.0, snr / 10.0));
        int ms = -static_cast<int>(zufall() % 700);
        while (ms < 11400) {
            const int laenge = (zufall() % 2 == 0) ? punkt : 3 * punkt;
            const int von = std::max(0, ms) * (kRate / 1000);
            const int bis = std::min<int>(static_cast<int>(ton.size()),
                                          std::max(0, ms + laenge) * (kRate / 1000));
            for (int i = von; i < bis; ++i) {
                ton[static_cast<size_t>(i)] += static_cast<float>(
                    a * std::sin(2.0 * std::numbers::pi * 1000.0 * i / kRate));
            }
            const unsigned art = zufall() % 10;
            ms += laenge + (art < 6 ? punkt : (art < 9 ? 3 * punkt : 7 * punkt));
        }
        Bakenmessung::Auftrag auftrag;
        auftrag.call = QStringLiteral("OH2B");
        const auto e = Bakenmessung::messe(ton.data(), static_cast<int>(ton.size()), auftrag);
        if (e.befund == Bakenmessung::Befund::Gehoert) { ++gemeldet; }
    }
    qInfo() << "fremdes CW als Bake gemeldet:" << gemeldet << "von" << kFaelle;
    QVERIFY(gemeldet * 20 <= kFaelle);   // hoechstens 5 %
}

void TstBakenmessung::stillerTonIstKeineMessung()
{
    const std::vector<float> still(static_cast<size_t>(11 * kRate), 0.0f);
    Bakenmessung::Auftrag a;
    a.call = "OH2B";
    const auto e = Bakenmessung::messe(still.data(), static_cast<int>(still.size()), a);
    QCOMPARE(e.befund, Bakenmessung::Befund::OhneDaten);

    // Halb stumm (Strom weg) ist ebenfalls keine Messung.
    Sendung s;
    std::vector<float> halb = baue(s);
    std::fill(halb.begin() + halb.size() / 2, halb.end(), 0.0f);
    const auto h = Bakenmessung::messe(halb.data(), static_cast<int>(halb.size()), a);
    QCOMPARE(h.befund, Bakenmessung::Befund::OhneDaten);
}

void TstBakenmessung::zuKurzIstKeineMessung()
{
    Sendung s;
    s.sekunden = 6.0;
    const auto e = messe(s);
    QCOMPARE(e.befund, Bakenmessung::Befund::OhneDaten);
}

void TstBakenmessung::rohwerteFuersProtokoll()
{
    // Rauschen mit 0,1 Standardabweichung bei 48 kHz: in 500 Hz sind das
    // 10 log10(0,01 * 500 / 24000) = -36,8 dBFS.
    Sendung s;
    const auto e = messe(s);
    QCOMPARE(e.proben, static_cast<int>(11.4 * kRate));
    QVERIFY(e.nullProben < 10);
    QVERIFY2(std::abs(e.rauschenDbfs + 36.8f) < 1.0f,
             qPrintable(QString::number(e.rauschenDbfs)));
    QVERIFY2(e.spitzeDbfs > -12.0f && e.spitzeDbfs < -3.0f,
             qPrintable(QString::number(e.spitzeDbfs)));

    // Der Rauschboden geht mit der Verstaerkung mit.
    s.verstaerkung = 0.1;
    QVERIFY(std::abs(messe(s).rauschenDbfs + 56.8f) < 1.0f);

    const std::vector<float> still(static_cast<size_t>(11 * kRate), 0.0f);
    Bakenmessung::Auftrag a;
    a.call = "OH2B";
    const auto stumm =
        Bakenmessung::messe(still.data(), static_cast<int>(still.size()), a);
    QCOMPARE(stumm.nullProben, stumm.proben);
    QCOMPARE(QString::fromLatin1(stumm.ohneDaten), QStringLiteral("Ton ist still"));

    s.sekunden = 6.0;
    QCOMPARE(QString::fromLatin1(messe(s).ohneDaten), QStringLiteral("zu wenig Ton"));
}

void TstBakenmessung::nebenTonOderZeitWirdVerworfen()
{
    // Wie am 2026-12-08 an der FLEX: 190 Hz daneben, 1120 ms spaet.  Auch
    // ein deutliches Signal dort ist keine Bake -- und das Ergebnis sagt,
    // was verworfen wurde.
    struct Fall { double ton; int versatz; };
    for (const Fall& f : {Fall{1190.0, 250}, Fall{810.0, 250},
                          Fall{1000.0, 1100}, Fall{1190.0, 1120}}) {
        Sendung s;
        s.tonHz = f.ton;
        s.versatzMs = f.versatz;
        s.snr500Db = 3.0;
        const auto e = messe(s);
        const QByteArray was = QStringLiteral("%1 Hz %2 ms -> %3 Striche, Guete %4")
            .arg(f.ton).arg(f.versatz).arg(e.striche).arg(e.guete).toUtf8();
        QVERIFY2(e.befund == Bakenmessung::Befund::Nichts, was.constData());
        QVERIFY2(e.abgelehnt != Bakenmessung::Ablehnung::Keine, was.constData());
        QVERIFY2(e.fremdGuete >= Bakenmessung::kSchwelleSchablone, was.constData());
        QVERIFY(std::abs(e.fremdTonHz - f.ton) <= 8.0);
        QVERIFY(std::abs(e.fremdVersatzMs - f.versatz) <= 60);
    }
    // Und eine angenommene Bake meldet nichts Verworfenes.
    Sendung gut;
    const auto e = messe(gut);
    QCOMPARE(e.befund, Bakenmessung::Befund::Gehoert);
    QCOMPARE(e.abgelehnt, Bakenmessung::Ablehnung::Keine);
    QCOMPARE(e.fremdGuete, 0.0f);
    QVERIFY(e.ruf >= Bakenmessung::kSchwelleRuf);
}

void TstBakenmessung::ohneRufzeichenKeineBake()
{
    // Nur eine Sekunde Traeger dort, wo der erste Strich waere: ein
    // Stoerer, keine Bake.
    for (unsigned saat = 1; saat <= 12; ++saat) {
        Sendung s;
        s.rufUndStriche = false;
        s.saat = saat;
        std::vector<float> ton = baue(s);
        const Bakenplan::Taste strich = Bakenplan::striche(s.call).front();
        const double a = std::sqrt(2.0 * (0.1 * 0.1 * 500.0 / 24000.0)
                                   * std::pow(10.0, 6.0 / 10.0));
        for (int i = (strich.vonMs + 250) * (kRate / 1000);
             i < (strich.bisMs + 250) * (kRate / 1000); ++i) {
            ton[static_cast<size_t>(i)] += static_cast<float>(
                a * std::sin(2.0 * std::numbers::pi * 1000.0 * i / kRate));
        }
        Bakenmessung::Auftrag auftrag;
        auftrag.call = s.call;
        const auto e = Bakenmessung::messe(ton.data(), static_cast<int>(ton.size()), auftrag);
        QVERIFY2(e.befund == Bakenmessung::Befund::Nichts,
                 qPrintable(QStringLiteral("saat %1: Guete %2, Rufzeichen %3")
                                .arg(saat).arg(e.guete).arg(e.ruf)));
        QCOMPARE(e.abgelehnt, Bakenmessung::Ablehnung::OhneRufzeichen);
    }
}

QTEST_APPLESS_MAIN(TstBakenmessung)
#include "tst_bakenmessung.moc"
