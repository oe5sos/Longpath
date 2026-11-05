// =================================================================
// tests/tst_msk144_takt.cpp  (Longpath)
// =================================================================
//
// Der Takt für MSK144. Nicht das Dekodieren — das steht in
// tst_msk144_ldpc und tst_msk144_ende_zu_ende. Hier geht es um die
// Übergabe, und die hat drei Stellen, an denen man sich vertut,
// **ohne dass es auffällt**:
//
//  1. **Die Blockgröße.** `msk_144_40_rtd` liest fest 7168 Proben
//     und ignoriert den Längenparameter ganz. Wer 4096 gibt, gibt
//     zur Hälfte alten Ton — und bekommt Zeilen, die aus zwei
//     Perioden zusammengesetzt sind.
//  2. **Die Puffergröße.** Es nullt bis 8192. Wer 7168 belegt,
//     schreibt in fremden Speicher.
//  3. **`s_istart`.** Daraus rechnet der Dekoder die gemeldete
//     Zeit (`tsec = s_istart / 12000`). Läuft der Zähler über eine
//     Periodengrenze weiter, steht in jeder Zeile eine falsche
//     Zeit — und bei Meteorscatter ist die Zeit die halbe
//     Information.
//
// Keine dieser drei bringt eine Fehlermeldung. Darum sind sie hier
// einzeln festgehalten.
//
// =================================================================
// Modification history (Longpath):
//   2026-11-05 — Original for Longpath by Martin Fischer (OE5SOS),
//                 AI-assisted via Anthropic Claude (Claude Code).
// =================================================================

#include <QtTest>

#include <cmath>
#include <vector>

#include "core/Msk144Stream.h"

using Longpath::Msk144Decode;
using Longpath::Msk144Stream;

namespace {

/// Ein Dekoder, der nicht dekodiert, sondern Buch führt.
class BuchfuehrenderDekoder : public Msk144Decoder
{
public:
    struct Ruf
    {
        int laenge{0};
        double istart{0};
        bool rptDb{false};
        bool warRtd{false};
        /// Was in 7168..8191 stand, als der Ruf kam.
        bool schwanzWarNull{false};
        /// Die erste Probe — damit der Prüfstand sehen kann, ob
        /// fortlaufend übergeben wird.
        double erste{0};
    };

    QVector<Ruf> rufe;

    void msk_144_40_rtd(double* dat, int n, double s_istart,
                        bool rpt_db_msk) override
    {
        Ruf r;
        r.laenge = n;
        r.istart = s_istart;
        r.rptDb = rpt_db_msk;
        r.warRtd = true;
        r.erste = dat[0];
        r.schwanzWarNull = true;
        for (int i = Msk144Stream::kBlockProben;
             i < Msk144Stream::kPufferProben; ++i) {
            if (dat[i] != 0.0) { r.schwanzWarNull = false; break; }
        }
        rufe.append(r);
        // Absichtlich NICHT weiterrufen: dieser Lauf prüft die
        // Übergabe, nicht die Rechnung.
    }

    void msk_144_40_decode(double* dat, int npts_in, double s_istart,
                           bool rpt_db_msk) override
    {
        Ruf r;
        r.laenge = npts_in;
        r.istart = s_istart;
        r.rptDb = rpt_db_msk;
        r.warRtd = false;
        r.erste = dat[0];
        rufe.append(r);
    }

    /// Eine Zeile melden, als käme sie aus der Rechnung. Das Format
    /// ist MSHVs (`print_rtd_decode_text`): elf Felder, die
    /// Nachricht an Stelle 6.
    void melde(const QString& text, double t0, int snr, char ident,
               int fest)
    {
        QStringList l;
        l << QStringLiteral("0000")
          << QString::number(t0, 'f', 1)
          << QString()
          << QString::number(snr)
          << QString()
          << QStringLiteral("0")
          << text
          << QStringLiteral("1")
          << QStringLiteral("0")
          << QStringLiteral("2.5")
          << (QString(QLatin1Char(ident)) + QLatin1Char(' ')
              + QString::number(fest));
        EmitDecodetText(l, false, true);
    }

    /// Eine Liste unveraendert melden -- fuer die Faelle, die kaputte
    /// Listen pruefen.
    void meldeRoh(const QStringList& l) { EmitDecodetText(l, false, true); }

    /// Genau wie MSHV eine Zeile an das eigene Rufzeichen meldet:
    /// `SetDecodetTextMsk2DL` sendet BEIDE Signale.
    void meldeWieMshvAnMich(const QStringList& l)
    {
        SetDecodetTextMsk2DL(l);
    }
};

/// Ein Stück Ton, 48 kHz Stereo, mit erkennbaren Werten.
std::vector<float> ton(int frames, float ab = 0.0f)
{
    std::vector<float> d(size_t(frames) * 2);
    for (int i = 0; i < frames; ++i) {
        const float v = ab + float(i) * 1e-6f;
        d[size_t(2 * i)] = v;
        d[size_t(2 * i + 1)] = v;
    }
    return d;
}

} // namespace

class TstMsk144Takt : public QObject
{
    Q_OBJECT

private slots:

    // ── Die drei stillen Fallen ───────────────────────────────────

    /// Jeder Block ist **genau** 7168 Proben lang.
    void jederBlockIstGenauSiebentausendEinhundertAchtundsechzig()
    {
        Msk144Stream strom;
        BuchfuehrenderDekoder dek;
        strom.setzeDekoder(&dek);
        qint64 jetzt = 0;
        strom.setClock([&jetzt] { return jetzt; });

        // 48 kHz, zwei Sekunden -> 24000 Proben bei 12 kHz ->
        // drei ganze Blöcke (3 × 7168 = 21504).
        const std::vector<float> d = ton(96000);
        strom.feedAudio(d.data(), 96000);

        QVERIFY2(!dek.rufe.isEmpty(), "kein einziger Block kam an");
        for (const auto& r : dek.rufe) {
            QCOMPARE(r.laenge, Msk144Stream::kBlockProben);
        }
        QCOMPARE(dek.rufe.size(), 3);
    }

    /// Der Puffer ist 8192 groß, und 7168..8191 sind **null**, wenn
    /// der Dekoder ihn bekommt. Wäre er nur 7168 groß, hätte der
    /// Dekoder in fremden Speicher geschrieben.
    void derPufferIstAchttausendEinhundertZweiundneunzigUndHintenNull()
    {
        Msk144Stream strom;
        BuchfuehrenderDekoder dek;
        strom.setzeDekoder(&dek);
        qint64 jetzt = 0;
        strom.setClock([&jetzt] { return jetzt; });

        const std::vector<float> d = ton(96000, 1.0f);
        strom.feedAudio(d.data(), 96000);

        QVERIFY(!dek.rufe.isEmpty());
        for (const auto& r : dek.rufe) {
            QVERIFY2(r.schwanzWarNull,
                     "7168..8191 war nicht null -- der Dekoder haette "
                     "dort hineingeschrieben");
        }
    }

    /// `s_istart` zählt in Probenschritten von 7168 hoch.
    void sIstartZaehltInBlockschritten()
    {
        Msk144Stream strom;
        BuchfuehrenderDekoder dek;
        strom.setzeDekoder(&dek);
        qint64 jetzt = 0;
        strom.setClock([&jetzt] { return jetzt; });

        const std::vector<float> d = ton(96000);
        strom.feedAudio(d.data(), 96000);

        QVERIFY(dek.rufe.size() >= 3);
        for (int i = 0; i < dek.rufe.size(); ++i) {
            QCOMPARE(dek.rufe[i].istart,
                     double(qint64(i) * Msk144Stream::kBlockProben));
        }
    }

    /// Und er fängt an einer Periodengrenze **wieder bei null** an.
    /// Täte er das nicht, stünde in jeder Zeile der zweiten Periode
    /// eine Zeit von über 15 s.
    void anDerPeriodengrenzeFaengtSIstartWiederBeiNullAn()
    {
        Msk144Stream strom;
        BuchfuehrenderDekoder dek;
        strom.setzeDekoder(&dek);
        qint64 jetzt = 0;
        strom.setClock([&jetzt] { return jetzt; });

        const std::vector<float> d = ton(96000);
        strom.feedAudio(d.data(), 96000);
        const int vorher = dek.rufe.size();
        QVERIFY(vorher > 0);
        QVERIFY(dek.rufe.last().istart > 0.0);

        // Über die Grenze.
        jetzt = Msk144Stream::kPeriodeMs;
        strom.feedAudio(d.data(), 96000);

        QVERIFY2(dek.rufe.size() > vorher, "nach der Grenze kam nichts");
        QCOMPARE(dek.rufe[vorher].istart, 0.0);
    }

    // ── Der Weg, der im Betrieb zählt ─────────────────────────────

    /// Laufend ist die Vorgabe. Für Meteorscatter ist der andere Weg
    /// nutzlos: ein Burst dauert Bruchteile einer Sekunde.
    void laufendIstDieVorgabe()
    {
        Msk144Stream strom;
        QVERIFY(strom.laufend());
    }

    /// Der Dekoder bekommt `s_f_rtd` gesetzt — ohne das nimmt er den
    /// falschen Weg.
    void derDekoderWeissWelcherWeg()
    {
        Msk144Stream strom;
        BuchfuehrenderDekoder dek;
        strom.setzeDekoder(&dek);
        QVERIFY(dek.s_f_rtd);

        strom.setzeLaufend(false);
        QVERIFY(!dek.s_f_rtd);
        strom.setzeLaufend(true);
        QVERIFY(dek.s_f_rtd);
    }

    /// Jeder Block fährt das **heutige** Format (77 Bit), nicht das
    /// alte „MSKMS".
    void jederBlockFaehrtDasHeutigeFormat()
    {
        Msk144Stream strom;
        BuchfuehrenderDekoder dek;
        strom.setzeDekoder(&dek);
        qint64 jetzt = 0;
        strom.setClock([&jetzt] { return jetzt; });

        const std::vector<float> d = ton(96000);
        strom.feedAudio(d.data(), 96000);
        QVERIFY(!dek.rufe.isEmpty());
        for (const auto& r : dek.rufe) { QVERIFY(!r.rptDb); }
    }

    /// Am Stück: ein Ruf mit dem ganzen Fenster, nicht viele kleine.
    void amStueckKommtEinEinzigerRuf()
    {
        Msk144Stream strom;
        BuchfuehrenderDekoder dek;
        strom.setzeDekoder(&dek);
        strom.setzeLaufend(false);
        qint64 jetzt = 0;
        strom.setClock([&jetzt] { return jetzt; });

        const std::vector<float> d = ton(96000);
        strom.feedAudio(d.data(), 96000);
        // Während der Periode: nichts.
        QCOMPARE(dek.rufe.size(), 0);

        jetzt = Msk144Stream::kPeriodeMs;
        strom.feedAudio(d.data(), 48);   // löst das Schließen aus

        QCOMPARE(dek.rufe.size(), 1);
        QVERIFY(!dek.rufe[0].warRtd);

        // ── Der Umtaster hat eine Anlaufzeit ──────────────────────
        //
        // Zwei Sekunden bei 48 kHz sind 24000 Proben bei 12 kHz.
        // Gemessen kamen beim ERSTEN Mal **22301** -- 1699 zu wenig.
        // Das ist kein Verlust im Takt, sondern r8brains
        // Einschwingen: der Polyphasenfilter muss seine
        // Verzoegerungskette fuellen, und die ersten Proben gehen
        // dabei auf.
        //
        // Dass es ein EINMALIGES Einschwingen ist und kein laufender
        // Verlust von sieben Prozent, haelt der naechste Fall fest.
        // Ueber ein 15-s-Fenster waeren es 1699 von 180000, also die
        // ersten 0,14 s nach dem Einschalten.
        QVERIFY2(dek.rufe[0].laenge > 20000 && dek.rufe[0].laenge <= 24000,
                 qPrintable(QStringLiteral("npts=%1, erwartet 20000..24000")
                                .arg(dek.rufe[0].laenge)));
    }

    /// Der Umtaster verliert nur **einmal**. Ab der zweiten Periode
    /// kommt der ganze Ton an -- sonst waere jede Periode um sieben
    /// Prozent kurz, und das waere ein Fehler.
    void derUmtasterVerliertNurEinmal()
    {
        Msk144Stream strom;
        BuchfuehrenderDekoder dek;
        strom.setzeDekoder(&dek);
        strom.setzeLaufend(false);
        qint64 jetzt = 0;
        strom.setClock([&jetzt] { return jetzt; });

        const std::vector<float> d = ton(96000);

        // Erste Periode.
        strom.feedAudio(d.data(), 96000);
        jetzt = Msk144Stream::kPeriodeMs;
        strom.feedAudio(d.data(), 96000);
        // Zweite Periode.
        jetzt = 2 * Msk144Stream::kPeriodeMs;
        strom.feedAudio(d.data(), 48);

        QCOMPARE(dek.rufe.size(), 2);
        const int erste = dek.rufe[0].laenge;
        const int zweite = dek.rufe[1].laenge;
        qInfo("  erste Periode: %d Proben, zweite: %d (von 24000)",
              erste, zweite);
        QVERIFY2(zweite > erste,
                 qPrintable(QStringLiteral("zweite (%1) nicht groesser als "
                                           "erste (%2) -- dann ist es kein "
                                           "Einschwingen, sondern ein "
                                           "laufender Verlust")
                                .arg(zweite).arg(erste)));
        QVERIFY2(zweite >= 23900,
                 qPrintable(QStringLiteral("zweite Periode nur %1 von 24000")
                                .arg(zweite)));
    }

    // ── Die elf Felder ───────────────────────────────────────────

    /// Die Nachricht steht an Stelle **6**. Das ist nicht geraten:
    /// MSHVs `SetDecodetTextMsk2DL` liest genau `list.at(6)` und
    /// sucht darin das eigene Rufzeichen.
    void dieNachrichtStehtAnStelleSechs()
    {
        Msk144Stream strom;
        BuchfuehrenderDekoder dek;
        strom.setzeDekoder(&dek);
        qint64 jetzt = 0;
        strom.setClock([&jetzt] { return jetzt; });
        const std::vector<float> d = ton(4800);
        strom.feedAudio(d.data(), 4800);   // setzt den Periodenbeginn

        QVector<Msk144Decode> gefunden;
        connect(&strom, &Msk144Stream::zeileGefunden,
                [&gefunden](const Msk144Decode& z, const QDateTime&) {
                    gefunden.append(z);
                });

        dek.melde(QStringLiteral("OE3ABC OE5SOS JN78"), 3.7, -8, '*', 1523);

        QCOMPARE(gefunden.size(), 1);
        QCOMPARE(gefunden[0].text, QStringLiteral("OE3ABC OE5SOS JN78"));
        QCOMPARE(gefunden[0].snrDb, -8);
        QCOMPARE(gefunden[0].kennung, QStringLiteral("*"));
        QVERIFY(std::abs(gefunden[0].tSekunden - 3.7) < 0.05);
        QVERIFY(std::abs(gefunden[0].freqHz - 1523.0) < 0.5);
    }

    /// Eine Liste von aussen hineingeben (fuer die Faelle, die
    /// kaputte Listen pruefen).
    /// Steht hier und nicht im Pruefstand, weil `EmitDecodetText`
    /// geschuetzt ist -- was richtig ist: nur der Dekoder meldet.
    /// Eine zu kurze Liste wird verworfen, nicht halb gelesen.
    void eineZuKurzeListeWirdVerworfen()
    {
        Msk144Stream strom;
        BuchfuehrenderDekoder dek;
        strom.setzeDekoder(&dek);

        int gezaehlt = 0;
        connect(&strom, &Msk144Stream::zeileGefunden,
                [&gezaehlt](const Msk144Decode&, const QDateTime&) {
                    ++gezaehlt;
                });

        QStringList kurz;
        kurz << QStringLiteral("0000") << QStringLiteral("1.0")
             << QString() << QStringLiteral("-5");
        dek.meldeRoh(kurz);
        QCOMPARE(gezaehlt, 0);
    }

    /// Eine leere Nachricht ist keine Zeile.
    void eineLeereNachrichtIstKeineZeile()
    {
        Msk144Stream strom;
        BuchfuehrenderDekoder dek;
        strom.setzeDekoder(&dek);

        int gezaehlt = 0;
        connect(&strom, &Msk144Stream::zeileGefunden,
                [&gezaehlt](const Msk144Decode&, const QDateTime&) {
                    ++gezaehlt;
                });

        dek.melde(QStringLiteral("   "), 1.0, -5, '*', 1500);
        QCOMPARE(gezaehlt, 0);
    }

    /// Eine Zeile mit meinem Rufzeichen meldet MSHV ZWEIMAL
    /// (`SetDecodetTextMsk2DL` sendet beide Signale). Sie darf nur
    /// einmal im Fenster stehen.
    void eineZeileAnMichStehtNurEinmalDa()
    {
        Msk144Stream strom;
        BuchfuehrenderDekoder dek;
        strom.setzeDekoder(&dek);
        dek.s_MyCall = QStringLiteral("OE5SOS");
        dek.s_MyBaseCall = QStringLiteral("OE5SOS");

        int gezaehlt = 0;
        connect(&strom, &Msk144Stream::zeileGefunden,
                [&gezaehlt](const Msk144Decode&, const QDateTime&) {
                    ++gezaehlt;
                });

        // Genau so, wie MSHV es tut: erst auf dem RX-Weg, dann
        // allgemein.
        QStringList l;
        l << QStringLiteral("0000") << QStringLiteral("2.0") << QString()
          << QStringLiteral("-3") << QString() << QStringLiteral("0")
          << QStringLiteral("OE5SOS OE3ABC -03") << QStringLiteral("1")
          << QStringLiteral("0") << QStringLiteral("2.0")
          << QStringLiteral("* 1500");
        dek.meldeWieMshvAnMich(l);

        QCOMPARE(gezaehlt, 1);
    }

    // ── Buchführung über die Periode ──────────────────────────────

    /// Das Periodenende wird AUCH ohne Fund gemeldet. Ein stiller
    /// Dekoder und eine stille Periode sehen sonst gleich aus.
    void dasPeriodenendeWirdAuchOhneFundGemeldet()
    {
        Msk144Stream strom;
        BuchfuehrenderDekoder dek;
        strom.setzeDekoder(&dek);
        qint64 jetzt = 0;
        strom.setClock([&jetzt] { return jetzt; });

        int perioden = 0;
        int letzteFunde = -1;
        connect(&strom, &Msk144Stream::periodeVorbei,
                [&](const QDateTime&, int funde) {
                    ++perioden;
                    letzteFunde = funde;
                });

        const std::vector<float> d = ton(96000);
        strom.feedAudio(d.data(), 96000);
        jetzt = Msk144Stream::kPeriodeMs;
        strom.feedAudio(d.data(), 48);

        QCOMPARE(perioden, 1);
        QCOMPARE(letzteFunde, 0);
    }

    /// Und mit Fund zählt es mit.
    void mitFundZaehltDiePeriodeMit()
    {
        Msk144Stream strom;
        BuchfuehrenderDekoder dek;
        strom.setzeDekoder(&dek);
        qint64 jetzt = 0;
        strom.setClock([&jetzt] { return jetzt; });

        int letzteFunde = -1;
        connect(&strom, &Msk144Stream::periodeVorbei,
                [&letzteFunde](const QDateTime&, int funde) {
                    letzteFunde = funde;
                });

        const std::vector<float> d = ton(4800);
        strom.feedAudio(d.data(), 4800);
        dek.melde(QStringLiteral("CQ OE5SOS JN78"), 1.0, -5, '*', 1500);
        dek.melde(QStringLiteral("CQ OE3ABC JN77"), 2.0, -9, '*', 1600);

        jetzt = Msk144Stream::kPeriodeMs;
        strom.feedAudio(d.data(), 48);
        QCOMPARE(letzteFunde, 2);
    }

    /// `s_time` ist nicht Zierde: daran erkennt MSHVs Dupe-Filter die
    /// Periode (`msk144_decode.cpp:2397`). Sie muss je Periode
    /// anders sein -- sonst schluckt der Filter in der zweiten
    /// Periode eine Nachricht, die er in der ersten schon sah.
    void sTimeWechseltMitDerPeriode()
    {
        Msk144Stream strom;
        BuchfuehrenderDekoder dek;
        strom.setzeDekoder(&dek);
        qint64 jetzt = 0;
        strom.setClock([&jetzt] { return jetzt; });

        const std::vector<float> d = ton(4800);
        strom.feedAudio(d.data(), 4800);
        const QString ersteZeit = dek.s_time;
        QVERIFY2(!ersteZeit.isEmpty(), "s_time wurde nie gesetzt");

        jetzt = Msk144Stream::kPeriodeMs;
        strom.feedAudio(d.data(), 4800);
        QVERIFY2(dek.s_time != ersteZeit,
                 qPrintable(QStringLiteral("s_time blieb %1 -- dann haelt "
                                           "der Dupe-Filter die zweite "
                                           "Periode fuer die erste")
                                .arg(dek.s_time)));
    }

    /// Und sie ist innerhalb einer Periode gleich -- sonst waere der
    /// Filter innerhalb der Periode wirkungslos, und jeder Burst
    /// stuende mehrfach da.
    void sTimeBleibtInnerhalbDerPeriodeGleich()
    {
        Msk144Stream strom;
        BuchfuehrenderDekoder dek;
        strom.setzeDekoder(&dek);
        qint64 jetzt = 0;
        strom.setClock([&jetzt] { return jetzt; });

        const std::vector<float> d = ton(4800);
        strom.feedAudio(d.data(), 4800);
        const QString erste = dek.s_time;
        jetzt = 7000;   // noch dieselbe 15-s-Periode
        strom.feedAudio(d.data(), 4800);
        QCOMPARE(dek.s_time, erste);
    }

    // ── Was nicht abstürzen darf ──────────────────────────────────

    void ohneDekoderWirdDerTonVerworfen()
    {
        Msk144Stream strom;
        qint64 jetzt = 0;
        strom.setClock([&jetzt] { return jetzt; });
        const std::vector<float> d = ton(96000);
        strom.feedAudio(d.data(), 96000);
        strom.periodeSchliessen();
        QCOMPARE(strom.gepufferteProben(), 0);
    }

    void nullzeigerUndNullframesStuerzenNicht()
    {
        Msk144Stream strom;
        BuchfuehrenderDekoder dek;
        strom.setzeDekoder(&dek);
        strom.feedAudio(nullptr, 1024);
        const std::vector<float> d = ton(16);
        strom.feedAudio(d.data(), 0);
        strom.feedAudio(d.data(), -5);
        QCOMPARE(dek.rufe.size(), 0);
    }

    /// Ein Wechsel des Wegs mitten in der Periode wirft den
    /// halbvollen Vorrat weg -- er gehört nicht in den neuen Takt.
    void einWegwechselWirftDenHalbenVorratWeg()
    {
        Msk144Stream strom;
        BuchfuehrenderDekoder dek;
        strom.setzeDekoder(&dek);
        qint64 jetzt = 0;
        strom.setClock([&jetzt] { return jetzt; });

        // Nur ein halber Block.
        const std::vector<float> d = ton(12000);
        strom.feedAudio(d.data(), 12000);
        QVERIFY(strom.gepufferteProben() > 0);
        QCOMPARE(dek.rufe.size(), 0);

        strom.setzeLaufend(false);
        QCOMPARE(strom.gepufferteProben(), 0);
    }
};

QTEST_MAIN(TstMsk144Takt)
#include "tst_msk144_takt.moc"
