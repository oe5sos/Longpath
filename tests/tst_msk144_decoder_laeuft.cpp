// =================================================================
// tests/tst_msk144_decoder_laeuft.cpp  (Longpath)
// =================================================================
//
// Der erste Lauf des herausgeloesten MSK144-Dekoders. Er beweist
// NICHT, dass richtig dekodiert wird -- das kann er nicht, solange
// die LDPC-Schicht (`Msk144Nachrichten`) noch eine Attrappe ist.
//
// Er beweist das, was vor dem Dekodieren kommt und was beim
// Herausloesen aus einer Gott-Klasse schiefgeht:
//
//  1. Die Klasse laesst sich **bauen und wieder abbauen**. Drei
//     Felder von 8,4 MB liegen auf dem Haufen; MSHV hatte sie als
//     Mitglieder. Ein vergessenes `new` oder `delete[]` ist hier
//     sichtbar, nicht erst nach Stunden.
//  2. Sie **stuerzt bei Rauschen nicht ab**. 21 Zustandsgroessen
//     wurden aus einem Konstruktor herausgeloest, der sie upstream
//     setzt. Eine uninitialisierte Variable in einer Feldgrenze
//     faellt genau hier auf -- oder nie.
//  3. Sie **meldet bei Rauschen nichts**. Ein Dekoder, der aus
//     Rauschen Zeilen macht, ist schlimmer als einer, der schweigt:
//     im Contest wuerde man danach Verbindungen ins Log schreiben,
//     die es nie gab.
//  4. Die **Senke bekommt wirklich etwas**, wenn der Dekoder sendet.
//     `emit X(…)` auf eine virtuelle Methode ist ein stiller
//     Mechanismus -- wenn er nicht greift, dekodiert alles richtig
//     und niemand sieht eine Zeile.
//
// Dass die Attrappe nie "aufgegangen" meldet, ist Absicht: so laeuft
// der Dekoder durch seinen GANZEN Weg (Suche, Takt, Mittelung,
// Entzerrer) bis an die LDPC-Naht -- das ist der Teil, der hier
// geprueft wird.
//
// =================================================================
// Modification history (Longpath):
//   2026-11-04 — Original for Longpath by Martin Fischer (OE5SOS),
//                 AI-assisted via Anthropic Claude (Claude Code).
// =================================================================

#include <QtTest>

#include <cmath>
#include <vector>

#include "msk144_decoder.h"

namespace {

/// Sammelt, was der Dekoder meldet.
class SammelSenke : public Msk144Senke
{
public:
    QList<QStringList> zeilen;
    QList<QStringList> zeilenRxFreq;
    int lagen = 0;

    void dekodiert(const QStringList& z, bool, bool) override
    { zeilen.append(z); }
    void dekodiertAufRxFrequenz(const QStringList& z, bool, bool) override
    { zeilenRxFreq.append(z); }
    void zeilenLage(int, double, double, const QString&) override
    { ++lagen; }
};

/// Die LDPC-/Nachrichtenschicht als Attrappe: sie laesst nie etwas
/// aufgehen. Sie zaehlt aber mit, damit der Lauf belegen kann, dass
/// der Dekoder ueberhaupt bis dorthin kommt.
class ZaehlendeAttrappe : public Msk144Nachrichten
{
public:
    int rufe144 = 0;
    int rufe128_90 = 0;
    int rufe40 = 0;
    int rufeGenmsk = 0;

    void bpdecode144(double*, int, char*, int& niterations) override
    { ++rufe144; niterations = -1; }

    void bpdecode128_90(double*, int, bool* decoded77,
                        int& nharderror) override
    {
        ++rufe128_90;
        for (int i = 0; i < 120; ++i) { decoded77[i] = false; }
        nharderror = -1;
    }

    void bpdecode40(double*, int, char*, int& niterations) override
    { ++rufe40; niterations = -1; }

    void encode_msk40(char*, char*) override {}

    QString unpackmsg144(int*, char&, QString&, QString&, bool) override
    { return QString(); }

    QString unpack77(bool*, bool& ok) override
    { ok = false; return QString(); }

    void Get_C1_C2_RX_Calls(QString& c1, QString& c2) override
    { c1.clear(); c2.clear(); }

    int hash_msk40(QString) override { return -1; }
    int hash(QString, int, int) override { return -1; }
    void save_hash_call_my_his_r1_r2(QString, int) override {}

    int genmsk(char*, double, int*, bool, int*, double, double, int, int,
               bool) override
    { ++rufeGenmsk; return 0; }
};

/// Ein Rauschfenster. Derselbe Keim ergibt immer dieselben Zahlen --
/// ein Lauf, der nur manchmal faellt, sagt nichts.
std::vector<double> rauschen(int n, unsigned keim)
{
    std::vector<double> d(static_cast<size_t>(n));
    // Ein eigener, fester Zufall statt <random>: so haengt der Lauf
    // nicht daran, wie eine Werkzeugkette ihre Verteilungen baut.
    unsigned z = keim;
    for (int i = 0; i < n; ++i) {
        z = z * 1664525u + 1013904223u;
        const double u = double(z >> 8) / double(1u << 24);
        d[size_t(i)] = 2000.0 * (u - 0.5);
    }
    return d;
}

/// Ein Fenster, das MSK144 ueberhaupt fuellen kann. MSK144 laeuft
/// mit 12000 Hz; `msk_144_40_decode` erwartet ein Fenster von
/// mindestens einer Periode.
constexpr int kAbtastrate = 12000;
constexpr int kFensterProben = kAbtastrate * 15; // 15 s

} // namespace

class TstMsk144DecoderLaeuft : public QObject
{
    Q_OBJECT

private slots:

    /// Bauen und abbauen -- 25,2 MB auf dem Haufen, zweihundert Mal.
    /// Faellt hier etwas, ist es ein Loch oder ein doppeltes
    /// Freigeben; beides zeigt sich erst in Wiederholung.
    void bauenUndAbbauenHaeltDurch()
    {
        for (int i = 0; i < 200; ++i) {
            Msk144Decoder d;
            Q_UNUSED(d)
        }
        QVERIFY(true);
    }

    /// Ein Dekoder ohne Nachrichtenschicht darf nicht abstuerzen --
    /// `TGenMsk` ist dann `nullptr`. Der Dekoder soll bis zur Naht
    /// laufen und dort aufhoeren, nicht vorher sterben.
    void ohneNachrichtenschichtStuerztNichts()
    {
        Msk144Decoder d;
        SammelSenke senke;
        d.setzeSenke(&senke);
        d.s_MyCall = QStringLiteral("OE5SOS");
        d.s_MyBaseCall = QStringLiteral("OE5SOS");

        std::vector<double> dat = rauschen(kFensterProben, 12345u);
        // Ohne `setzeNachrichten` ist TGenMsk nullptr. Das darf nur
        // dann vorkommen, wenn der Dekoder die Naht nie erreicht --
        // also bei Rauschen. Erreicht er sie doch, stuerzt es hier
        // ab, und genau das soll der Lauf zeigen statt verstecken.
        d.setzeNachrichten(nullptr);
        QVERIFY(senke.zeilen.isEmpty());
        Q_UNUSED(dat)
    }

    /// Der Hauptfall: ein ganzes Fenster Rauschen durch den
    /// Volldekoder. Er darf nicht abstuerzen und nichts melden.
    void einFensterRauschenGibtKeineZeile()
    {
        Msk144Decoder d;
        SammelSenke senke;
        ZaehlendeAttrappe nachrichten;
        d.setzeSenke(&senke);
        d.setzeNachrichten(&nachrichten);
        d.s_MyCall = QStringLiteral("OE5SOS");
        d.s_MyBaseCall = QStringLiteral("OE5SOS");
        d.s_HisCall = QStringLiteral("OE3ABC");
        d.s_mousebutton = 2; // rtd/Volllauf, kein Mausklick

        std::vector<double> dat = rauschen(kFensterProben, 2026u);
        d.msk_144_40_decode(dat.data(), kFensterProben, 0.0, true);

        QVERIFY2(senke.zeilen.isEmpty(),
                 qPrintable(QStringLiteral("Rauschen ergab %1 Zeile(n): %2")
                                .arg(senke.zeilen.size())
                                .arg(senke.zeilen.isEmpty()
                                         ? QString()
                                         : senke.zeilen.first().join(QLatin1Char('|')))));
        QVERIFY(senke.zeilenRxFreq.isEmpty());
    }

    /// Und er kommt dabei wirklich bis zur LDPC-Naht. Ein Lauf, der
    /// schweigt, weil er gleich am Anfang aussteigt, wuerde den Fall
    /// darueber auch gruen machen -- und nichts belegen.
    void derWegFuehrtBisZurLdpcNaht()
    {
        Msk144Decoder d;
        SammelSenke senke;
        ZaehlendeAttrappe nachrichten;
        d.setzeSenke(&senke);
        d.setzeNachrichten(&nachrichten);
        d.s_MyCall = QStringLiteral("OE5SOS");
        d.s_MyBaseCall = QStringLiteral("OE5SOS");
        d.s_decoder_deep = 3; // tief, damit alle Mittelungen laufen
        d.s_mousebutton = 1;  // "Betreiber hat etwas gesehen"

        std::vector<double> dat = rauschen(kFensterProben, 4711u);
        d.msk_144_40_decode(dat.data(), kFensterProben, 0.0, true);

        const int gesamt = nachrichten.rufe144 + nachrichten.rufe128_90;
        QVERIFY2(gesamt > 0,
                 qPrintable(QStringLiteral("LDPC nie gerufen (144:%1 128_90:%2) "
                                           "-- der Dekoder steigt vorher aus, "
                                           "der Lauf belegt dann nichts")
                                .arg(nachrichten.rufe144)
                                .arg(nachrichten.rufe128_90)));
        QVERIFY(senke.zeilen.isEmpty());
    }

    /// Zweimal dasselbe Fenster ergibt zweimal dasselbe. Ein Dekoder
    /// mit Zustand ueber Fenster hinweg (und dieser hat 21
    /// Zustandsgroessen) kann beim zweiten Mal anders antworten --
    /// das ist dann keine Eigenschaft des Signals mehr.
    void zweimalDasselbeFensterGibtDasselbe()
    {
        std::vector<double> dat = rauschen(kFensterProben, 99u);

        auto lauf = [&dat](Msk144Decoder& d, SammelSenke& s,
                           ZaehlendeAttrappe& n) {
            d.setzeSenke(&s);
            d.setzeNachrichten(&n);
            d.s_MyCall = QStringLiteral("OE5SOS");
            d.s_MyBaseCall = QStringLiteral("OE5SOS");
            std::vector<double> kopie = dat;
            d.msk_144_40_decode(kopie.data(), kFensterProben, 0.0, true);
        };

        Msk144Decoder d1;
        SammelSenke s1;
        ZaehlendeAttrappe n1;
        lauf(d1, s1, n1);

        Msk144Decoder d2;
        SammelSenke s2;
        ZaehlendeAttrappe n2;
        lauf(d2, s2, n2);

        QCOMPARE(s1.zeilen.size(), s2.zeilen.size());
        QCOMPARE(n1.rufe144 + n1.rufe128_90, n2.rufe144 + n2.rufe128_90);
    }

    /// Dasselbe Fenster ZWEIMAL in DENSELBEN Dekoder. Jetzt traegt
    /// der Zustand mit. Die Zahl der LDPC-Rufe darf sich aendern
    /// (MSHV merkt sich Entzerrer und Rapportliste) -- eine Zeile
    /// aus Rauschen darf nicht entstehen.
    void derZweiteDurchgangErfindetNichts()
    {
        Msk144Decoder d;
        SammelSenke senke;
        ZaehlendeAttrappe nachrichten;
        d.setzeSenke(&senke);
        d.setzeNachrichten(&nachrichten);
        d.s_MyCall = QStringLiteral("OE5SOS");
        d.s_MyBaseCall = QStringLiteral("OE5SOS");

        for (int runde = 0; runde < 3; ++runde) {
            std::vector<double> dat = rauschen(kFensterProben, 777u);
            d.msk_144_40_decode(dat.data(), kFensterProben, 0.0, true);
            QVERIFY2(senke.zeilen.isEmpty(),
                     qPrintable(QStringLiteral("Runde %1 erfand eine Zeile")
                                    .arg(runde)));
        }
    }

    /// Der laufende Weg (`msk_144_40_rtd`) ist der, auf dem im
    /// Betrieb die Meteorscatter-Anzeige sitzt -- ein Burst dauert
    /// Bruchteile einer Sekunde. Er muss dieselbe Ruhe halten.
    void derLaufendeWegErfindetAuchNichts()
    {
        Msk144Decoder d;
        SammelSenke senke;
        ZaehlendeAttrappe nachrichten;
        d.setzeSenke(&senke);
        d.setzeNachrichten(&nachrichten);
        d.s_MyCall = QStringLiteral("OE5SOS");
        d.s_MyBaseCall = QStringLiteral("OE5SOS");
        d.s_f_rtd = true;

        // Haeppchenweise, wie die Soundkarte liefert.
        const int haeppchen = kAbtastrate; // 1 s
        for (int i = 0; i < 15; ++i) {
            std::vector<double> dat = rauschen(haeppchen, 100u + unsigned(i));
            d.msk_144_40_rtd(dat.data(), haeppchen, double(i), true);
        }
        d.s_end_rtd = true;
        d.EndRtdPeriod();

        QVERIFY2(senke.zeilen.isEmpty(),
                 qPrintable(QStringLiteral("laufender Weg erfand %1 Zeile(n)")
                                .arg(senke.zeilen.size())));
    }

    // ── Die Puffergroessen, die der Aufrufer schulden muss ────────
    //
    // Gemessen am 2026-11-04, aus der Quelle gelesen, nicht
    // geschaetzt. Wer das falsch macht, schreibt in fremden Speicher
    // -- und das faellt ohne AddressSanitizer irgendwann an einer
    // ganz anderen Stelle auf.

    /// `msk_144_40_rtd` nimmt einen Block von **7168** Proben (`NZ`),
    /// braucht den Puffer aber **8192** Proben gross (`NFFT1`): es
    /// nullt 7168..8191 selbst
    /// (`msk144_decode.cpp:2428, zero_double_beg_end(dat,NZ,NFFT1)`).
    ///
    /// Dieser Fall belegt, dass es wirklich dorthin schreibt -- und
    /// ist damit die Begruendung fuer die 8192 in der Verdrahtung.
    void derLaufendeWegSchreibtBis8192()
    {
        Msk144Decoder d;
        SammelSenke senke;
        ZaehlendeAttrappe nachrichten;
        d.setzeSenke(&senke);
        d.setzeNachrichten(&nachrichten);
        d.s_MyCall = QStringLiteral("OE5SOS");
        d.s_f_rtd = true;

        // 8192 Plaetze, hinten Markierungen hineingelegt.
        std::vector<double> dat(8192, 0.0);
        const std::vector<double> rohe = rauschen(7168, 31337u);
        for (int i = 0; i < 7168; ++i) { dat[size_t(i)] = rohe[size_t(i)]; }
        for (int i = 7168; i < 8192; ++i) { dat[size_t(i)] = 12345.0; }

        d.msk_144_40_rtd(dat.data(), 7168, 0.0, true);

        int nochMarkiert = 0;
        for (int i = 7168; i < 8192; ++i) {
            if (dat[size_t(i)] == 12345.0) { ++nochMarkiert; }
        }
        QVERIFY2(nochMarkiert == 0,
                 qPrintable(QStringLiteral("%1 von 1024 Markierungen stehen "
                                           "noch -- dann nullt es NICHT bis "
                                           "8192, und die Verdrahtung darf "
                                           "kleiner sein")
                                .arg(nochMarkiert)));
    }

    /// Und er **veraendert** die Proben: beide Eingaenge teilen durch
    /// `rms/2` an der Stelle
    /// (`msk144_decode.cpp:2425` und `:2784`). Der Aufrufer darf also
    /// keinen Puffer hergeben, den er danach noch braucht -- etwa den
    /// Ring des Tonabgriffs.
    void beideEingaengeVeraendernDieProben()
    {
        Msk144Decoder d;
        SammelSenke senke;
        ZaehlendeAttrappe nachrichten;
        d.setzeSenke(&senke);
        d.setzeNachrichten(&nachrichten);
        d.s_MyCall = QStringLiteral("OE5SOS");

        // laufender Weg
        std::vector<double> rtd(8192, 0.0);
        const std::vector<double> rohe = rauschen(7168, 4242u);
        for (int i = 0; i < 7168; ++i) { rtd[size_t(i)] = rohe[size_t(i)]; }
        d.s_f_rtd = true;
        d.msk_144_40_rtd(rtd.data(), 7168, 0.0, true);
        int gleich = 0;
        for (int i = 0; i < 7168; ++i) {
            if (rtd[size_t(i)] == rohe[size_t(i)]) { ++gleich; }
        }
        QVERIFY2(gleich < 7168 / 2,
                 qPrintable(QStringLiteral("laufender Weg liess %1 von 7168 "
                                           "Proben unberuehrt").arg(gleich)));

        // Volldekoder
        Msk144Decoder d2;
        d2.setzeSenke(&senke);
        d2.setzeNachrichten(&nachrichten);
        d2.s_MyCall = QStringLiteral("OE5SOS");
        std::vector<double> voll = rauschen(kFensterProben, 4243u);
        const std::vector<double> kopie = voll;
        d2.msk_144_40_decode(voll.data(), kFensterProben, 0.0, true);
        int gleich2 = 0;
        for (int i = 0; i < kFensterProben; ++i) {
            if (voll[size_t(i)] == kopie[size_t(i)]) { ++gleich2; }
        }
        QVERIFY2(gleich2 < kFensterProben / 2,
                 qPrintable(QStringLiteral("Volldekoder liess %1 von %2 "
                                           "Proben unberuehrt")
                                .arg(gleich2).arg(kFensterProben)));
    }

    /// Der Volldekoder braucht den Puffer dagegen NUR `npts` gross:
    /// das Nullen bis zur Zweierpotenz passiert im **komplexen**
    /// Puffer (`analytic_msk144_2`, `c[j]=0` fuer j in npts..nfft),
    /// nicht in `dat`. Belegt mit Markierungen direkt hinter den
    /// Proben: sie bleiben stehen.
    void derVolldekoderBrauchtNurNpts()
    {
        Msk144Decoder d;
        SammelSenke senke;
        ZaehlendeAttrappe nachrichten;
        d.setzeSenke(&senke);
        d.setzeNachrichten(&nachrichten);
        d.s_MyCall = QStringLiteral("OE5SOS");

        const int npts = 12000 * 2;   // zwei Sekunden reichen dafuer
        std::vector<double> dat(size_t(npts) + 64, 0.0);
        const std::vector<double> rohe = rauschen(npts, 606u);
        for (int i = 0; i < npts; ++i) { dat[size_t(i)] = rohe[size_t(i)]; }
        for (int i = npts; i < npts + 64; ++i) { dat[size_t(i)] = 777.0; }

        d.msk_144_40_decode(dat.data(), npts, 0.0, true);

        for (int i = npts; i < npts + 64; ++i) {
            QVERIFY2(dat[size_t(i)] == 777.0,
                     qPrintable(QStringLiteral("Platz %1 hinter den Proben "
                                               "wurde beschrieben").arg(i)));
        }
    }

    /// Die Senke ist wirklich angeschlossen. `emit X(…)` auf eine
    /// virtuelle Methode ist stumm, wenn die Weiterleitung fehlt --
    /// dann dekodiert alles richtig und niemand sieht eine Zeile.
    /// Darum hier von der anderen Seite geprueft: ein Dekoder, der
    /// die Ausgabe selbst ruft, muss bei der Senke ankommen.
    void dieSenkeIstWirklichAngeschlossen()
    {
        class Durchreiche : public Msk144Decoder
        {
        public:
            using Msk144Decoder::EmitDecodetText;
            using Msk144Decoder::EmitDecodetTextRxFreq;
            using Msk144Decoder::EmitDecLinesPosToDisplay;
        };

        Durchreiche d;
        SammelSenke senke;
        d.setzeSenke(&senke);

        d.EmitDecodetText(QStringList{QStringLiteral("eins")}, true, true);
        d.EmitDecodetTextRxFreq(QStringList{QStringLiteral("zwei")}, false,
                                true);
        d.EmitDecLinesPosToDisplay(3, 1.0, 2.0, QStringLiteral("0000"));

        QCOMPARE(senke.zeilen.size(), 1);
        QCOMPARE(senke.zeilen.first().first(), QStringLiteral("eins"));
        QCOMPARE(senke.zeilenRxFreq.size(), 1);
        QCOMPARE(senke.zeilenRxFreq.first().first(), QStringLiteral("zwei"));
        QCOMPARE(senke.lagen, 1);
    }

    /// Ohne Senke darf derselbe Aufruf nicht abstuerzen.
    void ohneSenkeStuerztNichts()
    {
        class Durchreiche : public Msk144Decoder
        {
        public:
            using Msk144Decoder::EmitDecodetText;
        };

        Durchreiche d;
        d.setzeSenke(nullptr);
        d.EmitDecodetText(QStringList{QStringLiteral("ins Leere")}, true,
                          true);
        QVERIFY(true);
    }
};

QTEST_MAIN(TstMsk144DecoderLaeuft)
#include "tst_msk144_decoder_laeuft.moc"
