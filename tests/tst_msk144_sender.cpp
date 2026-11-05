// =================================================================
// tests/tst_msk144_sender.cpp  (Longpath)
// =================================================================
//
// Sender gegen eigenen Empfänger: eine selbst erzeugte
// MSK144-Aussendung muss der eigene Dekoder wieder lesen.
//
// ── Was dieser Lauf fängt und was nicht ─────────────────────────────
//
// Er fängt **keine** Vertauschung, die beide Richtungen betrifft:
// derselbe Fehler hin und zurück hebt sich auf
// (`feedback-sender-gegen-eigenen-empfaenger`). Dafür braucht es
// eine unabhängige Quelle — bei MSK144 wäre das WSJT-X' Fortran
// (`lib/genmsk144.f90`, liegt unter `~/Longpath/wsjtx`) oder eine
// echte Aussendung am Gerät.
//
// Er fängt dagegen alles, was zwischen Kodierer und Dekoder liegt
// und beim Herauslösen aus MSHVs Gott-Klasse zerbrechen konnte: die
// Tafeln, die beim ersten Aufruf gebaut werden, die
// Symbolreihenfolge, die Tonlage, die Rahmenlänge, der
// Entzerrer-Zustand. Und er fängt die stillste aller Möglichkeiten:
// dass der Dekoder **gar nichts** findet.
//
// ── Die Zahlen, aus der Quelle gelesen ──────────────────────────────
//
// `genmsk` (`msk144_encode.cpp`):
//
// | | |
// | --- | --- |
// | Symbole je Rahmen | 144 |
// | Proben je Symbol | `nsps = 6 * koef_srate` |
// | Rahmen bei 12 kHz | **864** Proben = **72 ms** (= `NSPM` im Dekoder) |
// | Tonlagen | `f0 = 1000` Hz, `df = 1000` Hz → 1000 und 2000 Hz |
// | Vollaussteuerung | `8380000` von 8388607 (24 Bit) |
//
// Die beiden Tonlagen sind nicht beliebig: 12000/6 = 2000 Baud, MSK
// weicht um ein Viertel davon ab, also 1500 ± 500 Hz. Das ist die
// Rechnung, die hinter den zwei Werten steht.
//
// =================================================================
// Modification history (Longpath):
//   2026-11-05 — Original for Longpath by Martin Fischer (OE5SOS),
//                 AI-assisted via Anthropic Claude (Claude Code).
// =================================================================

#include <QtTest>

#include <cmath>
#include <vector>

#include "core/Msk144Pack77.h"
#include "core/Ft8Rufzeichen.h"
#include "msk144_ldpc.h"

using Longpath::Msk144Pack77;
using Longpath::Ft8Rufzeichenspeicher;

namespace {

constexpr int kAbtastrate = 12000;
constexpr int kRahmenProben = 864;   // NSPM
constexpr double kVollaussteuerung = 8380000.0;

/// **Der Maßstab, ohne den der laufende Dekoder nie aufmacht.**
///
/// `msk144_decode.cpp:2419`: `if (rms < 1.0) goto end;` — ohne
/// Meldung, ohne Spur. Longpaths Ton läuft von −1 bis +1, der RMS
/// liegt also bei etwa 0,5 und das Tor bleibt zu.
///
/// Gemessen am 2026-11-05: 27 Kombinationen aus Versatz, Rahmenzahl
/// und Suchtiefe — ungeskaliert **0 von 27**, geskaliert
/// **27 von 27**.
///
/// Der Wert ist MSHVs eigener: `decoderms.cpp:2697` füllt seinen
/// Puffer mit `raw24 * 0.000390625` (= 1/2560), sein Ton läuft also
/// bis 8388607/2560 ≈ 3277.
constexpr double kProbenMassstab = 8388607.0 / 2560.0;

/// Einen MSK144-Rahmen erzeugen. Gibt die Zahl der Proben zurück.
int rahmenErzeugen(Msk144Ldpc& ldpc, const QString& text,
                   std::vector<int>& iwave)
{
    char nachricht[64] = {0};
    const QByteArray roh = text.toLatin1();
    const int n = qMin(roh.size(), 50);
    memcpy(nachricht, roh.constData(), size_t(n));
    for (int i = n; i < 50; ++i) { nachricht[i] = ' '; }

    int i4tone[256] = {0};
    iwave.assign(4096, 0);

    // `samfac` 1.0, `koef_srate` 1.0, `ichk` 0, `mode` 0 (MSK144),
    // `msk144ms` false (heutiges Format).
    return ldpc.genmsk(nachricht, 1.0, i4tone, true, iwave.data(),
                       double(kAbtastrate), 1.0, 0, 0, false);
}

/// Einen Rahmen so oft hintereinander legen, dass der Dekoder sein
/// Fenster voll hat, mit Rauschen davor und dahinter — so kommt ein
/// Meteor-Burst an.
std::vector<double> alsBurst(const std::vector<int>& iwave, int proben,
                             int wiederholungen, int stilleVorn,
                             double rauschPegel, unsigned keim)
{
    const int gesamt = stilleVorn + proben * wiederholungen + stilleVorn;
    std::vector<double> d(size_t(gesamt), 0.0);
    unsigned z = keim;
    auto rausch = [&z, rauschPegel] {
        z = z * 1664525u + 1013904223u;
        const double u = double(z >> 8) / double(1u << 24);
        return kProbenMassstab * rauschPegel * (u - 0.5);
    };
    for (int i = 0; i < gesamt; ++i) { d[size_t(i)] = rausch(); }
    for (int w = 0; w < wiederholungen; ++w) {
        for (int i = 0; i < proben; ++i) {
            d[size_t(stilleVorn + w * proben + i)] +=
                kProbenMassstab * double(iwave[size_t(i)])
                / kVollaussteuerung;
        }
    }
    return d;
}

/// Sammelt, was der Dekoder meldet.
class SammelSenke : public Msk144Senke
{
public:
    QStringList nachrichten;
    void dekodiert(const QStringList& z, bool, bool) override
    {
        if (z.size() > 6) { nachrichten << z.at(6).trimmed(); }
    }
    void dekodiertAufRxFrequenz(const QStringList&, bool, bool) override {}
    void zeilenLage(int, double, double, const QString&) override {}
};

} // namespace

class TstMsk144Sender : public QObject
{
    Q_OBJECT

private slots:

    void init() { Ft8Rufzeichenspeicher::instanz().leeren(); }

    // ── Der Rahmen, nachgemessen ──────────────────────────────────

    /// 864 Proben, nicht mehr und nicht weniger. Das ist `NSPM` im
    /// Dekoder — wären es andere, würde der Dekoder nie aufsynchron.
    void einRahmenIstAchthundertVierundsechzigProben()
    {
        Msk144Ldpc ldpc(false);
        Msk144Pack77 pack;
        ldpc.setzePack(&pack);

        std::vector<int> iwave;
        const int n = rahmenErzeugen(ldpc, QStringLiteral("CQ OE5SOS JN78"),
                                     iwave);
        QCOMPARE(n, kRahmenProben);
    }

    /// Der Rahmen ist 72 ms lang. Daraus folgt alles andere: wie oft
    /// er in eine Periode passt (208 Mal in 15 s) und wie kurz ein
    /// Burst sein darf, damit noch einer ganz hineinfällt.
    void einRahmenDauertZweiundsiebzigMillisekunden()
    {
        const double ms = 1000.0 * double(kRahmenProben) / kAbtastrate;
        QVERIFY2(std::abs(ms - 72.0) < 0.01,
                 qPrintable(QStringLiteral("%1 ms").arg(ms)));
    }

    /// Die Hüllkurve ist voll ausgesteuert, aber nicht übersteuert.
    void dieHuellkurveIstVollAberNichtUebersteuert()
    {
        Msk144Ldpc ldpc(false);
        Msk144Pack77 pack;
        ldpc.setzePack(&pack);

        std::vector<int> iwave;
        const int n = rahmenErzeugen(ldpc, QStringLiteral("CQ OE5SOS JN78"),
                                     iwave);
        QVERIFY(n > 0);

        int groesste = 0;
        for (int i = 0; i < n; ++i) {
            groesste = qMax(groesste, std::abs(iwave[size_t(i)]));
        }
        // 8380000 ist der Wert im Quelltext, 8388607 die Grenze von
        // 24 Bit. Dazwischen muss der Gipfel liegen.
        QVERIFY2(groesste > 8000000 && groesste <= 8388607,
                 qPrintable(QStringLiteral("Gipfel %1").arg(groesste)));
    }

    /// Die zwei Tonlagen: 1000 und 2000 Hz. Gemessen über die
    /// Nulldurchgänge, nicht aus dem Quelltext abgelesen.
    void dieTonlagenLiegenBeiEintausendUndZweitausend()
    {
        Msk144Ldpc ldpc(false);
        Msk144Pack77 pack;
        ldpc.setzePack(&pack);

        std::vector<int> iwave;
        const int n = rahmenErzeugen(ldpc, QStringLiteral("CQ OE5SOS JN78"),
                                     iwave);
        QVERIFY(n == kRahmenProben);

        // Nulldurchgänge zählen -> mittlere Frequenz. Bei MSK
        // wechseln die Tonlagen laufend, der Mittelwert muss also
        // zwischen 1000 und 2000 liegen und beiden nahekommen.
        int durchgaenge = 0;
        for (int i = 1; i < n; ++i) {
            const bool a = iwave[size_t(i - 1)] >= 0;
            const bool b = iwave[size_t(i)] >= 0;
            if (a != b) { ++durchgaenge; }
        }
        const double sekunden = double(n) / kAbtastrate;
        const double mittel = double(durchgaenge) / 2.0 / sekunden;
        QVERIFY2(mittel > 1000.0 && mittel < 2000.0,
                 qPrintable(QStringLiteral("mittlere Tonlage %1 Hz -- "
                                           "erwartet zwischen 1000 und 2000")
                                .arg(mittel, 0, 'f', 1)));
    }

    // ── Der Beleg, der zählt ──────────────────────────────────────

    /// **Sender gegen eigenen Empfänger.** Ein Standardanruf, als
    /// Burst von acht Rahmen (576 ms) mitten in ein Rauschfenster
    /// gelegt — der Dekoder muss ihn lesen.
    void dieEigeneAussendungLiestDerEigeneDekoder()
    {
        Msk144Ldpc ldpc(false);
        Msk144Pack77 pack;
        ldpc.setzePack(&pack);

        std::vector<int> iwave;
        const QString text = QStringLiteral("CQ OE5SOS JN78");
        const int n = rahmenErzeugen(ldpc, text, iwave);
        QVERIFY2(n == kRahmenProben, "der Rahmen kam nicht heraus");

        // Der Dekoder braucht sein ganzes Fenster: 7168 Proben.
        // Acht Rahmen sind 6912 -- davor und dahinter etwas Stille.
        // Acht Rahmen sind 6912 Proben; `msk144spd` sieht genau
        // 8·NSPM = 6912. Mit Versatz 0 passt der Burst hinein.
        std::vector<double> dat =
            alsBurst(iwave, n, 8, 0, 0.02, 777u);
        dat.resize(8192, 0.0);

        Msk144Decoder dek;
        SammelSenke senke;
        Msk144Ldpc dekLdpc(true);
        Msk144Pack77 dekPack;
        dekLdpc.setzePack(&dekPack);
        dek.setzeSenke(&senke);
        dek.setzeNachrichten(&dekLdpc);
        dek.s_MyCall = QStringLiteral("OE3ABC");
        dek.s_MyBaseCall = QStringLiteral("OE3ABC");
        dek.s_f_rtd = true;
        dek.s_mousebutton = 2;
        dek.s_decoder_deep = 3;

        dek.msk_144_40_rtd(dat.data(), 7168, 0.0, false);

        QVERIFY2(!senke.nachrichten.isEmpty(),
                 "der eigene Dekoder hat die eigene Aussendung NICHT "
                 "gelesen -- das ist der Rundlauf, der zuerst stehen muss");
        QVERIFY2(senke.nachrichten.contains(text),
                 qPrintable(QStringLiteral("gelesen wurde: %1, erwartet: %2")
                                .arg(senke.nachrichten.join(QLatin1String(" / ")))
                                .arg(text)));
    }

    /// Und mit einem Rapport, der Form, die im Contest läuft.
    void auchEinRapportLaeuftRund()
    {
        Msk144Ldpc ldpc(false);
        Msk144Pack77 pack;
        ldpc.setzePack(&pack);

        std::vector<int> iwave;
        const QString text = QStringLiteral("OE3ABC OE5SOS +03");
        const int n = rahmenErzeugen(ldpc, text, iwave);
        QVERIFY(n == kRahmenProben);

        std::vector<double> dat = alsBurst(iwave, n, 8, 0, 0.02, 4242u);
        dat.resize(8192, 0.0);

        Msk144Decoder dek;
        SammelSenke senke;
        Msk144Ldpc dekLdpc(true);
        Msk144Pack77 dekPack;
        dekLdpc.setzePack(&dekPack);
        dek.setzeSenke(&senke);
        dek.setzeNachrichten(&dekLdpc);
        dek.s_MyCall = QStringLiteral("OE3ABC");
        dek.s_MyBaseCall = QStringLiteral("OE3ABC");
        dek.s_f_rtd = true;
        dek.s_mousebutton = 2;
        dek.s_decoder_deep = 3;

        dek.msk_144_40_rtd(dat.data(), 7168, 0.0, false);

        QVERIFY2(senke.nachrichten.contains(text),
                 qPrintable(QStringLiteral("gelesen: %1")
                                .arg(senke.nachrichten.join(QLatin1String(" / ")))));
    }

    /// **Die Gegenprobe.** Reines Rauschen ohne Aussendung darf
    /// NICHTS ergeben. Ohne diesen Fall könnte der Dekoder eine
    /// feste Zeile melden und die beiden Fälle darüber wären grün.
    void ohneAussendungFindetErNichts()
    {
        std::vector<int> leer(4096, 0);
        std::vector<double> dat = alsBurst(leer, 0, 0, 4096, 0.02, 999u);
        dat.resize(8192, 0.0);

        Msk144Decoder dek;
        SammelSenke senke;
        Msk144Ldpc dekLdpc(true);
        Msk144Pack77 dekPack;
        dekLdpc.setzePack(&dekPack);
        dek.setzeSenke(&senke);
        dek.setzeNachrichten(&dekLdpc);
        dek.s_MyCall = QStringLiteral("OE3ABC");
        dek.s_f_rtd = true;
        dek.s_mousebutton = 2;
        dek.s_decoder_deep = 3;

        dek.msk_144_40_rtd(dat.data(), 7168, 0.0, false);

        QVERIFY2(senke.nachrichten.isEmpty(),
                 qPrintable(QStringLiteral("aus Rauschen gelesen: %1")
                                .arg(senke.nachrichten.join(QLatin1String(" / ")))));
    }

    /// Ein **einzelner** Rahmen, 72 ms — der kürzeste Burst, der
    /// überhaupt eine ganze Nachricht trägt. Das ist die Grenze, um
    /// die es bei Meteorscatter geht.
    void einEinzigerRahmenReichtSchon()
    {
        Msk144Ldpc ldpc(false);
        Msk144Pack77 pack;
        ldpc.setzePack(&pack);

        std::vector<int> iwave;
        const QString text = QStringLiteral("CQ OE5SOS JN78");
        const int n = rahmenErzeugen(ldpc, text, iwave);
        QVERIFY(n == kRahmenProben);

        // Ein Rahmen, sauber, in die Mitte des Fensters.
        std::vector<double> dat(8192, 0.0);
        const int ab = 2000;
        for (int i = 0; i < n; ++i) {
            dat[size_t(ab + i)] = kProbenMassstab
                * double(iwave[size_t(i)]) / kVollaussteuerung;
        }

        Msk144Decoder dek;
        SammelSenke senke;
        Msk144Ldpc dekLdpc(true);
        Msk144Pack77 dekPack;
        dekLdpc.setzePack(&dekPack);
        dek.setzeSenke(&senke);
        dek.setzeNachrichten(&dekLdpc);
        dek.s_MyCall = QStringLiteral("OE3ABC");
        dek.s_f_rtd = true;
        dek.s_mousebutton = 2;
        dek.s_decoder_deep = 3;

        dek.msk_144_40_rtd(dat.data(), 7168, 0.0, false);

        QVERIFY2(senke.nachrichten.contains(text),
                 qPrintable(QStringLiteral("ein einzelner Rahmen reichte "
                                           "nicht; gelesen: %1")
                                .arg(senke.nachrichten.join(QLatin1String(" / ")))));
    }

    /// **Der Maßstab ist das Tor.** Dieselbe Aussendung, einmal in
    /// Longpaths Maßstab (±1) und einmal in MSHVs (±3277). Nur die
    /// zweite kommt durch — `rms < 1.0` lässt die erste gar nicht
    /// erst zum Dekoder.
    ///
    /// Dieser Fall ist die Gegenprobe zu allem oben: er zeigt, dass
    /// die anderen Fälle nicht aus Glück grün sind, und er fängt es,
    /// wenn jemand den Faktor später herausnimmt.
    void ohneDenMassstabOeffnetDasTorNicht()
    {
        Msk144Ldpc ldpc(false);
        Msk144Pack77 pack;
        ldpc.setzePack(&pack);

        std::vector<int> iwave;
        const QString text = QStringLiteral("CQ OE5SOS JN78");
        const int n = rahmenErzeugen(ldpc, text, iwave);
        QVERIFY(n == kRahmenProben);

        auto lauf = [&](double faktor) {
            std::vector<double> dat(8192, 0.0);
            for (int w = 0; w < 8; ++w) {
                for (int i = 0; i < n; ++i) {
                    const int k = w * n + i;
                    if (k < 7168) {
                        dat[size_t(k)] = faktor
                            * double(iwave[size_t(i)]) / kVollaussteuerung;
                    }
                }
            }
            Msk144Decoder dek;
            SammelSenke senke;
            Msk144Ldpc dekLdpc(true);
            Msk144Pack77 dekPack;
            dekLdpc.setzePack(&dekPack);
            dek.setzeSenke(&senke);
            dek.setzeNachrichten(&dekLdpc);
            dek.s_MyCall = QStringLiteral("OE3ABC");
            dek.s_f_rtd = true;
            dek.s_mousebutton = 2;
            dek.s_decoder_deep = 3;
            dek.msk_144_40_rtd(dat.data(), 7168, 0.0, false);
            return senke.nachrichten;
        };

        // Longpaths Maßstab: das Tor bleibt zu.
        const QStringList ohne = lauf(1.0);
        QVERIFY2(ohne.isEmpty(),
                 qPrintable(QStringLiteral("bei ±1 kam etwas durch: %1 -- "
                                           "dann ist das Tor nicht mehr bei "
                                           "rms<1.0, und der Maßstab waere "
                                           "unnoetig")
                                .arg(ohne.join(QLatin1String(" / ")))));

        // MSHVs Maßstab: es geht auf.
        const QStringList mit = lauf(kProbenMassstab);
        QVERIFY2(mit.contains(text),
                 qPrintable(QStringLiteral("mit Maßstab gelesen: %1")
                                .arg(mit.join(QLatin1String(" / ")))));
    }

    /// **Ohne Pack-Schicht erzeugt der Kodierer gar nichts.**
    ///
    /// Dieser Fall hat beim ersten Lauf einen SIGSEGV gebracht:
    /// `genmsk` ging in `m_pack->pack77()` auf einem Nullzeiger.
    /// Upstream konnte das nicht passieren — dort war die
    /// Pack-Schicht ein festes Mitglied der Gott-Klasse und immer
    /// da. In Longpath kommt sie von aussen, also kann sie fehlen.
    ///
    /// Null Proben heissen „keine Aussendung". Das ist besser als
    /// ein Rahmen aus Nullen, den man dann auch noch sendet: der
    /// würde Leistung auf die Antenne bringen und nichts
    /// übertragen.
    void ohnePackSchichtKommtKeinRahmen()
    {
        Msk144Ldpc ldpc(false);   // kein setzePack()
        std::vector<int> iwave;
        const int n = rahmenErzeugen(ldpc, QStringLiteral("CQ OE5SOS JN78"),
                                     iwave);
        QCOMPARE(n, 0);
        // Und der Puffer bleibt unberührt — es wird nicht halb
        // hineingeschrieben.
        for (int i = 0; i < 64; ++i) { QCOMPARE(iwave[size_t(i)], 0); }
    }
};

QTEST_APPLESS_MAIN(TstMsk144Sender)
#include "tst_msk144_sender.moc"
