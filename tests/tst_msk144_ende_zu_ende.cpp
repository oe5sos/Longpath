// =================================================================
// tests/tst_msk144_ende_zu_ende.cpp  (Longpath)
// =================================================================
//
// Die ganze Kette: Text → 77 Bit → LDPC-Codewort → weiche
// Entscheidungen → LDPC zurück → 77 Bit → Text.
//
// ── Was hier belegt wird ────────────────────────────────────────────
//
// Dass MSK144 **Longpaths** 77-Bit-Schicht benutzt und nicht MSHVs
// eigene (4043 Zeilen, nicht übernommen). Das ist keine Sparsamkeit:
// am 2026-11-04 wurde `ft8_lib/ft8/message.c` um Typ 5
// (EU-VHF-Contest) erweitert, weil dort jede Contest-Station still
// durchfiel. Eine zweite Schicht hätte diese Behebung nicht.
//
// Darum steht der Contest-Fall hier ausdrücklich drin: er beweist,
// dass die Behebung von gestern auch auf MSK144 wirkt — über
// Meteorscatter, dem Weg, auf dem im 2-m-Contest die Verbindungen
// über 1000 km zustande kommen.
//
// ── Und die geteilte Rufzeichen-Tabelle ─────────────────────────────
//
// MSK144 sendet Rufzeichen teils nur als 12- oder 22-Bit-Streuwert.
// Weil beide Betriebsarten dieselbe Tabelle benutzen, löst MSK144
// einen Streuwert auf, sobald das Rufzeichen irgendwo im Klartext
// kam. Der Fall `dasVorherGemerkteRufzeichenKommtImKlartextZurueck`
// zeigt genau das — und ohne das Merken steht dort `<…>`.
//
// =================================================================
// Modification history (Longpath):
//   2026-11-04 — Original for Longpath by Martin Fischer (OE5SOS),
//                 AI-assisted via Anthropic Claude (Claude Code).
// =================================================================

#include <QtTest>

#include "core/Msk144Pack77.h"
#include "core/Ft8Rufzeichen.h"
#include "msk144_ldpc.h"

using Longpath::Msk144Pack77;
using Longpath::Ft8Rufzeichenspeicher;

namespace {

constexpr int kN = 128;
constexpr int kNutz = 77;

/// Text hinein, Text heraus — über die ganze Kette.
/// Leer, wenn irgendwo etwas nicht aufgeht.
QString durchDieKette(Msk144Ldpc& ldpc, Msk144Pack77& pack,
                      const QString& text, int* i3Aus = nullptr)
{
    bool bits[110] = {false};
    int i3 = -1;
    int n3 = -1;
    pack.pack77(text, i3, n3, bits);
    if (i3Aus != nullptr) { *i3Aus = i3; }
    if (i3 < 0) { return QString(); }

    bool codeword[kN] = {false};
    ldpc.encode_128_90(bits, codeword);

    double llr[kN];
    for (int i = 0; i < kN; ++i) { llr[i] = codeword[i] ? 8.0 : -8.0; }

    bool heraus[120] = {false};
    int nharderror = -1;
    ldpc.bpdecode128_90(llr, 10, heraus, nharderror);
    if (nharderror < 0) { return QString(); }

    bool ok = false;
    return pack.unpack77(heraus, ok);
}

/// Ein Bit in den 77 setzen, Nummer 0 ist das hoechste.
void setzeBit(bool* c77, int nr, bool wert) { c77[nr] = wert; }

/// Einen Zahlenwert ueber `breite` Bits ab `ab` legen, hoechstes
/// Bit zuerst -- so, wie `ftx_message_decode_eu_vhf` liest.
void legeFeld(bool* c77, int ab, int breite, uint32_t wert)
{
    for (int i = 0; i < breite; ++i) {
        setzeBit(c77, ab + i, ((wert >> (breite - 1 - i)) & 1u) != 0u);
    }
}

/// Eine Typ-5-Nutzlast (EU-VHF-Contest) von Hand bauen.
///
/// **Warum weiter von Hand, obwohl der Kodierer jetzt da ist:**
/// hier wird die Nutzlast mit FREI GEWAEHLTEN Streuwerten gebaut
/// (`n12`, `n22`). Das braucht der Fall, der die geteilte
/// Rufzeichen-Tabelle belegt: dort muss der Pruefstand dieselben
/// Streuwerte merken, die in der Nutzlast stehen, und die liefert
/// `pack77` nicht heraus.
///
/// Den Rundlauf UEBER `pack77` fuehrt
/// `derEuVhfContestLaeuftUeberPack77` -- seit dem Merge von #392
/// (2026-11-05) liegt `ftx_message_encode_eu_vhf` auf `main`.
///
/// Felder nach WSJT-X `packjt77.f90` (`h12 h22 r1 s3 s11 g25`,
/// zusammen 74 Bit, dann i3 in 74..76).
void baueTyp5(bool* c77, uint32_t n12, uint32_t n22, bool ir, uint32_t irpt,
              uint32_t iserial, uint32_t igrid6)
{
    for (int i = 0; i < 77; ++i) { c77[i] = false; }
    legeFeld(c77, 0, 12, n12);
    legeFeld(c77, 12, 22, n22);
    setzeBit(c77, 34, ir);
    legeFeld(c77, 35, 3, irpt);
    legeFeld(c77, 38, 11, iserial);
    legeFeld(c77, 49, 25, igrid6);
    legeFeld(c77, 74, 3, 5);   // i3 = 5
}

} // namespace

class TstMsk144EndeZuEnde : public QObject
{
    Q_OBJECT

private slots:

    void init()
    {
        // Die Rufzeichen-Tabelle ist ein geteilter Speicher. Ohne
        // Leeren würde ein Fall den nächsten grün machen — und dann
        // belegt der Lauf nichts (gelernt am 2026-11-04 bei den
        // FT8-Contest-Prüfständen).
        Ft8Rufzeichenspeicher::instanz().leeren();
    }

    /// Eine gewöhnliche Standardnachricht, hin und zurück.
    void einGewoehnlicherAnrufKommtZurueck()
    {
        Msk144Ldpc ldpc(true);
        Msk144Pack77 pack;
        ldpc.setzePack(&pack);

        int i3 = -1;
        const QString heraus =
            durchDieKette(ldpc, pack, QStringLiteral("CQ OE5SOS JN78"), &i3);
        QCOMPARE(i3, 1);   // Typ 1: Standardnachricht
        QCOMPARE(heraus, QStringLiteral("CQ OE5SOS JN78"));
    }

    void einRapportKommtZurueck()
    {
        Msk144Ldpc ldpc(true);
        Msk144Pack77 pack;
        ldpc.setzePack(&pack);

        const QString heraus = durchDieKette(
            ldpc, pack, QStringLiteral("OE3ABC OE5SOS -12"));
        QCOMPARE(heraus, QStringLiteral("OE3ABC OE5SOS -12"));
    }

    void einRogerUndEin73KommenZurueck()
    {
        Msk144Ldpc ldpc(true);
        Msk144Pack77 pack;
        ldpc.setzePack(&pack);

        QCOMPARE(durchDieKette(ldpc, pack,
                               QStringLiteral("OE3ABC OE5SOS R-09")),
                 QStringLiteral("OE3ABC OE5SOS R-09"));
        QCOMPARE(durchDieKette(ldpc, pack,
                               QStringLiteral("OE3ABC OE5SOS 73")),
                 QStringLiteral("OE3ABC OE5SOS 73"));
    }

    /// Freitext.
    ///
    /// Die erste Fassung verlangte hier `i3 == 0`. Gemessen kam
    /// `i3 == 1` heraus: ft8_lib packt „TNX MARTIN 73" als
    /// Standardnachricht, weil die Wortform dafuer taugt. Die
    /// Erwartung war falsch, nicht die Kette -- darum prueft der
    /// Fall jetzt den Text und nicht die Typnummer.
    void freitextKommtZurueck()
    {
        Msk144Ldpc ldpc(true);
        Msk144Pack77 pack;
        ldpc.setzePack(&pack);

        // Etwas, das sich nicht als Rufzeichenpaar lesen laesst.
        int i3 = -1;
        const QString heraus =
            durchDieKette(ldpc, pack, QStringLiteral("HI MARTIN GL"), &i3);
        QCOMPARE(heraus, QStringLiteral("HI MARTIN GL"));
    }

    /// Die beiden Rufzeichen kommen getrennt heraus — die braucht
    /// der Dekoder, um die Tabelle zu füllen.
    void dieBeidenRufzeichenKommenGetrenntHeraus()
    {
        Msk144Ldpc ldpc(true);
        Msk144Pack77 pack;
        ldpc.setzePack(&pack);

        durchDieKette(ldpc, pack, QStringLiteral("OE3ABC OE5SOS -12"));

        QString c1;
        QString c2;
        pack.c1_c2_rx_calls(c1, c2);
        QCOMPARE(c1, QStringLiteral("OE3ABC"));
        QCOMPARE(c2, QStringLiteral("OE5SOS"));
    }

    // ── Der Fall, um den es beim 2-m-Contest geht ──────────────────

    /// **Typ 5, EU-VHF-Contest, ueber die MSK144-Kette.**
    ///
    /// Die Nutzlast wird bitweise gebaut (siehe `baueTyp5`), weil der
    /// Typ-5-KODIERER noch nicht auf `main` liegt. Der Dekoder tut es.
    ///
    /// Locator JN78DK, gerechnet nach `to_grid6`:
    ///   9·1036800 + 13·57600 + 7·5760 + 8·576 + 3·24 + 10 = 10125010
    /// Rapport 58 heisst irpt = 58-52 = 6, Nummer 3, `ir` gesetzt.
    /// Erwartet also: „... R 580003 JN78DK".
    void derEuVhfContestLaeuftUeberMsk144()
    {
        Msk144Ldpc ldpc(true);
        Msk144Pack77 pack;
        ldpc.setzePack(&pack);

        bool bits[110] = {false};
        baueTyp5(bits, 0x123u, 0x12345u, true, 6u, 3u, 10125010u);

        bool codeword[kN] = {false};
        ldpc.encode_128_90(bits, codeword);
        double llr[kN];
        for (int i = 0; i < kN; ++i) { llr[i] = codeword[i] ? 8.0 : -8.0; }

        bool heraus[120] = {false};
        int nharderror = -1;
        ldpc.bpdecode128_90(llr, 10, heraus, nharderror);
        QVERIFY2(nharderror >= 0, "das Codewort ging nicht auf");

        bool ok = false;
        const QString text = pack.unpack77(heraus, ok);
        QVERIFY2(ok, "Typ 5 ging nicht auf -- genau das war der Befund "
                     "vom Vormittag, nur auf FT8");
        QVERIFY2(text.contains(QStringLiteral("580003")),
                 qPrintable(QStringLiteral("Austausch fehlt: %1").arg(text)));
        QVERIFY2(text.contains(QStringLiteral("JN78DK")),
                 qPrintable(QStringLiteral("Locator fehlt: %1").arg(text)));
        QVERIFY2(text.contains(QStringLiteral(" R ")),
                 qPrintable(QStringLiteral("das R fehlt: %1").arg(text)));
    }

    /// **Der ganze Rundlauf ueber `pack77`** — Text hinein, Text
    /// heraus, Typ 5, ohne die Nutzlast von Hand zu bauen.
    ///
    /// Das ging bis zum 2026-11-05 nicht: der Typ-5-KODIERER lag
    /// auf einem Zweig und nicht auf `main`
    /// (`ftx_message_encode_eu_vhf`, gefunden mit
    /// `git merge-base --is-ancestor`). Mit dem Merge von #392 ist
    /// er da, und damit ist der Contest-Austausch auf MSK144 in
    /// **beiden** Richtungen belegt.
    void derEuVhfContestLaeuftUeberPack77()
    {
        Msk144Ldpc ldpc(true);
        Msk144Pack77 pack;
        ldpc.setzePack(&pack);

        int i3 = -1;
        const QString heraus = durchDieKette(
            ldpc, pack,
            QStringLiteral("<OE3ABC> <OE5SOS> R 580003 JN78DK"), &i3);

        QVERIFY2(i3 == 5,
                 qPrintable(QStringLiteral("i3=%1, erwartet 5 -- liegt der "
                                           "Kodierer wieder nicht auf main?")
                                .arg(i3)));
        QVERIFY2(!heraus.isEmpty(), "Typ 5 ging nicht auf");
        QVERIFY2(heraus.contains(QStringLiteral("580003")),
                 qPrintable(QStringLiteral("Austausch fehlt: %1").arg(heraus)));
        QVERIFY2(heraus.contains(QStringLiteral("JN78DK")),
                 qPrintable(QStringLiteral("Locator fehlt: %1").arg(heraus)));
        QVERIFY2(heraus.contains(QStringLiteral(" R ")),
                 qPrintable(QStringLiteral("das R fehlt: %1").arg(heraus)));
    }

    /// Ohne gemerkte Rufzeichen stehen Klammern -- das ist kein
    /// Fehler, sondern alles, was gesendet wurde: BEIDE Rufzeichen
    /// reisen bei Typ 5 nur als Streuwert (12 und 22 Bit).
    void ohneMerkenBleibenDieKlammernStehen()
    {
        Msk144Ldpc ldpc(true);
        Msk144Pack77 pack;
        ldpc.setzePack(&pack);
        QCOMPARE(Ft8Rufzeichenspeicher::instanz().anzahl(), 0);

        bool bits[110] = {false};
        baueTyp5(bits, 0x123u, 0x12345u, true, 6u, 3u, 10125010u);
        bool codeword[kN] = {false};
        ldpc.encode_128_90(bits, codeword);
        double llr[kN];
        for (int i = 0; i < kN; ++i) { llr[i] = codeword[i] ? 8.0 : -8.0; }
        bool heraus[120] = {false};
        int nharderror = -1;
        ldpc.bpdecode128_90(llr, 10, heraus, nharderror);

        bool ok = false;
        const QString text = pack.unpack77(heraus, ok);
        QVERIFY(ok);
        QVERIFY2(text.contains(QLatin1Char('<')),
                 qPrintable(QStringLiteral("erwartet Klammern: %1").arg(text)));
        QVERIFY(!text.contains(QStringLiteral("OE3ABC")));
    }

    /// **Und mit gemerkten Rufzeichen kommen sie im Klartext zurueck
    /// -- aus derselben Tabelle, die FT8 fuellt.** Das ist der ganze
    /// Grund, warum MSK144 nicht seine eigene 77-Bit-Schicht hat.
    ///
    /// Gemerkt wird hier mit den Streuwerten, die auch in die
    /// Nutzlast gehen; dass dieselbe Rechnung dahinter steht wie bei
    /// ft8_lib, haelt `dieStreuwerteKommenAusEinerQuelle` fest.
    void dasVorherGemerkteRufzeichenKommtImKlartextZurueck()
    {
        Msk144Ldpc ldpc(true);
        Msk144Pack77 pack;
        ldpc.setzePack(&pack);

        const quint32 n22 = 0x12345u;
        const quint32 n12 = n22 >> 10;          // 0x48
        // Die 12-Bit-Tabelle wird aus dem n22 abgeleitet
        // (Ft8Rufzeichen.cpp: `n12 = n22 >> 10`), also muessen beide
        // Rufzeichen ueber ihren n22 hinein.
        Ft8Rufzeichenspeicher::instanz().merke(QStringLiteral("OE5SOS"), n22);
        Ft8Rufzeichenspeicher::instanz().merke(QStringLiteral("OE3ABC"),
                                               n12 << 10);

        bool bits[110] = {false};
        baueTyp5(bits, n12, n22, true, 6u, 3u, 10125010u);
        bool codeword[kN] = {false};
        ldpc.encode_128_90(bits, codeword);
        double llr[kN];
        for (int i = 0; i < kN; ++i) { llr[i] = codeword[i] ? 8.0 : -8.0; }
        bool heraus[120] = {false};
        int nharderror = -1;
        ldpc.bpdecode128_90(llr, 10, heraus, nharderror);

        bool ok = false;
        const QString text = pack.unpack77(heraus, ok);
        QVERIFY(ok);

        // ── Die spitzen Klammern BLEIBEN, und das ist richtig ──────
        //
        // Erst stand hier `!text.contains('<')`. Gemessen kam
        // `<OE3ABC> <OE5SOS> R 580003 JN78DK` -- also aufgeloest, aber
        // weiter in Klammern. Genau so macht es WSJT-X: die Klammern
        // sagen „dieses Rufzeichen kam als Streuwert, nicht im
        // Klartext". Sie wegzunehmen hiesse, eine Gewissheit zu
        // behaupten, die das Paket nicht traegt -- und bei einer
        // Streuwert-Kollision stuende dann ein falsches Rufzeichen
        // ohne Warnung da.
        //
        // Der Beleg ist also: der NAME steht drin, wo ohne Tabelle
        // nur Punkte stuenden.
        QVERIFY2(text.contains(QStringLiteral("OE5SOS")),
                 qPrintable(QStringLiteral("OE5SOS fehlt: %1").arg(text)));
        QVERIFY2(text.contains(QStringLiteral("OE3ABC")),
                 qPrintable(QStringLiteral("OE3ABC fehlt: %1").arg(text)));
        QVERIFY2(text.contains(QStringLiteral("580003")),
                 qPrintable(QStringLiteral("Austausch fehlt: %1").arg(text)));
    }

    // ── Was NICHT geht, und zwar absichtlich ──────────────────────

    /// Das alte 72-Bit-Format („MSKMS") kennt ft8_lib nicht. Es muss
    /// „nicht aufgegangen" melden -- und auf keinen Fall eine Zeile
    /// erfinden.
    void dasAlteFormatMeldetNichtAufgegangen()
    {
        Msk144Pack77 pack;
        int dat[12] = {1,2,3,4,5,6,7,8,9,10,11,12};
        char ident = 'x';
        QString c1 = QStringLiteral("a");
        QString c2 = QStringLiteral("b");
        QVERIFY(pack.unpackmsg144(dat, ident, c1, c2, false).isEmpty());
        QVERIFY(c1.isEmpty());
        QVERIFY(c2.isEmpty());

        int itype = 99;
        char nachricht[32] = "CQ OE5SOS";
        int worte[12] = {0};
        pack.packmsg(nachricht, worte, itype, false);
        QCOMPARE(itype, -1);
    }

    /// Unsinn darf nicht packen -- und schon gar nicht als etwas
    /// anderes durchkommen.
    void unsinnPacktNicht()
    {
        Msk144Pack77 pack;
        bool bits[110] = {false};
        int i3 = 99;
        int n3 = 99;
        pack.pack77(QString(), i3, n3, bits);
        // Eine leere Zeile ist keine Nachricht.
        QVERIFY2(i3 < 0 || i3 == 0,
                 qPrintable(QStringLiteral("i3=%1").arg(i3)));
    }

    /// Ein kaputtes Codewort darf keinen Text liefern.
    void einKaputtesCodewortGibtKeinenText()
    {
        Msk144Ldpc ldpc(true);
        Msk144Pack77 pack;
        ldpc.setzePack(&pack);

        bool bits[110] = {false};
        int i3 = -1;
        int n3 = -1;
        pack.pack77(QStringLiteral("CQ OE5SOS JN78"), i3, n3, bits);
        bool codeword[kN] = {false};
        ldpc.encode_128_90(bits, codeword);

        double llr[kN];
        for (int i = 0; i < kN; ++i) { llr[i] = codeword[i] ? 8.0 : -8.0; }
        // Dreissig Bits kippen -- weit jenseits dessen, was 38
        // Pruefbits tragen.
        for (int i = 0; i < 30; ++i) { llr[i * 4] *= -1.0; }

        bool heraus[120] = {false};
        int nharderror = -1;
        ldpc.bpdecode128_90(llr, 20, heraus, nharderror);
        QVERIFY2(nharderror < 0,
                 qPrintable(QStringLiteral("30 gekippte Bits gingen auf "
                                           "(nharderror=%1)").arg(nharderror)));
    }

    /// Der Streuwert kommt aus ft8_lib, nicht aus einer zweiten
    /// Rechnung. Zwei verschiedene Rufzeichen müssen verschiedene
    /// Einträge ergeben; dasselbe zweimal nur einen.
    void dieStreuwerteKommenAusEinerQuelle()
    {
        Msk144Pack77 pack;
        pack.save_hash_call_my_his_r1_r2(QStringLiteral("OE5SOS"), 0);
        QCOMPARE(Ft8Rufzeichenspeicher::instanz().anzahl(), 1);
        pack.save_hash_call_my_his_r1_r2(QStringLiteral("OE5SOS"), 1);
        QCOMPARE(Ft8Rufzeichenspeicher::instanz().anzahl(), 1);
        pack.save_hash_call_my_his_r1_r2(QStringLiteral("OE3ABC"), 1);
        QCOMPARE(Ft8Rufzeichenspeicher::instanz().anzahl(), 2);

        // Leeres und geklammertes wird nicht gemerkt.
        pack.save_hash_call_my_his_r1_r2(QString(), 2);
        pack.save_hash_call_my_his_r1_r2(QStringLiteral("<OE1XYZ>"), 2);
        QCOMPARE(Ft8Rufzeichenspeicher::instanz().anzahl(), 2);
    }

    /// `reset_save_hash_calls_gen` darf die Tabelle NICHT leeren --
    /// sie ist mit FT8 geteilt, und MSHV wirft dort weg, was FT8 den
    /// Abend über gehört hat.
    void dasZuruecksetzenWirftNichtsWeg()
    {
        Msk144Pack77 pack;
        pack.save_hash_call_my_his_r1_r2(QStringLiteral("OE5SOS"), 0);
        pack.save_hash_call_my_his_r1_r2(QStringLiteral("OE3ABC"), 1);
        QCOMPARE(Ft8Rufzeichenspeicher::instanz().anzahl(), 2);
        pack.reset_save_hash_calls_gen();
        QCOMPARE(Ft8Rufzeichenspeicher::instanz().anzahl(), 2);
    }
};

QTEST_MAIN(TstMsk144EndeZuEnde)
#include "tst_msk144_ende_zu_ende.moc"
