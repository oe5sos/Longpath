// =================================================================
// src/core/Msk144Stream.cpp  (Longpath)
// =================================================================
//
// Warum MSK144 einen anderen Takt braucht als FT8, und warum die
// Blockgröße keine Wahl ist: siehe Kopf von Msk144Stream.h.
//
// =================================================================
// Modification history (Longpath):
//   2026-11-05 — Original for Longpath by Martin Fischer (OE5SOS),
//                 AI-assisted via Anthropic Claude (Claude Code).
// =================================================================

#include "core/Msk144Stream.h"

#include "core/Resampler.h"

#include <QLoggingCategory>

#include <algorithm>

Q_LOGGING_CATEGORY(lcMsk144, "longpath.msk144")

namespace Longpath {

namespace {

/// Wie der FT8- und der CW-Abgriff.
constexpr double kQuellRate = 48000.0;

/// Wie viele Quellproben je Umtasterlauf. Dieselbe Größe wie in
/// Ft8Stream — groß genug, dass der Umtaster nicht je Probe gerufen
/// wird, klein genug für einen Puffer auf dem Stapel.
constexpr int kUmtastBlock = 1024;

/// ── Die Felder, die MSHV meldet ─────────────────────────────────────
///
/// Gemessen aus `msk144_decode.cpp` (`print_rtd_decode_text`, die
/// Zeile, die `s_list_rpt_msk` füllt). Dass Feld 6 die Nachricht ist,
/// bestätigt `SetDecodetTextMsk2DL` von der anderen Seite: es liest
/// genau `list.at(6)` und sucht darin das eigene Rufzeichen.
///
/// | Nr. | Inhalt |
/// | --- | --- |
/// | 0 | Zeitstempel (`s_time`) |
/// | 1 | Zeit in der Periode, eine Dezimale |
/// | 2 | **Burst-Dauer in ms** — leer, bis der Burst vorbei ist |
/// | 3 | Störabstand in dB |
/// | 4 | **MS-Rapport** (z. B. „26") — leer, bis der Burst vorbei ist |
/// | 5 | Frequenzabweichung |
/// | 6 | **die Nachricht** |
/// | 7 | Zahl der gemittelten Rahmen |
/// | 8 | behobene Bits |
/// | 9 | Augenöffnung, eine Dezimale |
/// | 10 | Kennung + Leerzeichen + Tonlage |
///
/// ── Felder 2 und 4: DIESELBE Zeile kommt ZWEIMAL ──────────────────
///
/// Die ersten beiden hatte ich als „leer" geführt. Sie sind es nur
/// beim ersten Mal. `msk144_decode.cpp:2650-2651`, wenn der Burst
/// zu Ende ist:
///
///     s_list_rpt_msk.replace(2, str_round_20ms(ping_width_msk));
///     s_list_rpt_msk.replace(4, GetStandardRPT(ping_width_msk, …));
///     SetDecodetTextMsk2DL(s_list_rpt_msk);     // nochmal!
///
/// Der Dekoder meldet also **zuerst**, sobald er die Nachricht
/// gelesen hat (ohne Dauer), und **nochmal**, wenn der Burst
/// vorbei ist (mit Dauer und Rapport). Wer das nicht weiß, hat
/// jeden Burst zweimal im Fenster stehen.
///
/// Feld 2 ist auf 20 ms gerundet und mindestens **72** —
/// `str_round_20ms` klemmt dort, und 72 ms ist genau ein Rahmen.
/// Feld 4 ist der klassische MS-Rapport aus dem Handbuch
/// (`GetStandardRPT`): Zehner = Dauerklasse 2…5, Einer = Stärke
/// 6…9, also „26" bis „59".
constexpr int kFeldZeit = 1;
constexpr int kFeldDauerMs = 2;
constexpr int kFeldSnr = 3;
constexpr int kFeldMsRapport = 4;
constexpr int kFeldNachricht = 6;
constexpr int kFeldKennungUndTon = 10;
constexpr int kFelderMindestens = 11;

} // namespace

/// Die Senke, die der Dekoder bedient.
class Msk144Stream::Senke : public Msk144Senke
{
public:
    explicit Senke(Msk144Stream* strom) : m_strom(strom) {}

    void dekodiert(const QStringList& zeile, bool, bool) override
    {
        m_strom->zeileAufnehmen(zeile);
    }

    /// MSHV meldet eine Zeile, die das eigene Rufzeichen trägt,
    /// ZUSÄTZLICH auf diesem Weg (`SetDecodetTextMsk2DL` sendet
    /// beide Signale). Hier wird sie darum verworfen — sonst stünde
    /// jeder Anruf an mich zweimal im Fenster.
    void dekodiertAufRxFrequenz(const QStringList&, bool, bool) override {}

    void zeilenLage(int, double, double, const QString&) override {}

private:
    Msk144Stream* m_strom;
};

Msk144Stream::Msk144Stream(QObject* parent)
    : QObject(parent),
      m_uhr([] { return QDateTime::currentMSecsSinceEpoch(); }),
      m_umtaster(std::make_unique<Resampler>(kQuellRate,
                                             double(kAbtastrate))),
      m_senke(std::make_unique<Senke>(this)),
      m_arbeit(kPufferProben, 0.0)
{
    m_vorrat.reserve(kBlockProben * 2);
}

Msk144Stream::~Msk144Stream() = default;

void Msk144Stream::setzeDekoder(Msk144Decoder* decoder)
{
    m_decoder = decoder;
    if (m_decoder != nullptr) {
        m_decoder->setzeSenke(m_senke.get());
        // Der Dekoder unterscheidet die beiden Wege selbst.
        m_decoder->s_f_rtd = m_laufend;
        // `s_mousebutton`: 0 = ganze Datei, 1/3 = Betreiber hat
        // etwas gesehen, 2 = laufend. MSHV lässt bei 1 und 3 eine
        // tiefere Suche laufen — im Dauerbetrieb wäre das zu teuer.
        m_decoder->s_mousebutton = 2;
    }
}

void Msk144Stream::setzeLaufend(bool laufend)
{
    if (m_laufend == laufend) { return; }
    m_laufend = laufend;
    if (m_decoder != nullptr) { m_decoder->s_f_rtd = laufend; }
    // Was im alten Takt schon gesammelt ist, gehört nicht in den
    // neuen.
    m_vorrat.clear();
    m_fenster.clear();
}

void Msk144Stream::feedAudio(const float* interleavedStereo, int frames)
{
    if (interleavedStereo == nullptr || frames <= 0) { return; }
    if (m_decoder == nullptr) { return; }

    const qint64 jetzt = m_uhr();
    const qint64 beginn = (jetzt / kPeriodeMs) * kPeriodeMs;

    // Erste Periode: an der nächsten Grenze anfangen, nicht
    // mittendrin — `s_istart` wäre sonst von Anfang an falsch, und
    // damit jede gemeldete Zeit.
    if (m_periodeBeginnMs < 0) {
        m_periodeBeginnMs = beginn;
        m_probenIndex = 0;
        m_fundeInPeriode = 0;
        m_vorrat.clear();
        m_fenster.clear();
    }

    if (beginn != m_periodeBeginnMs) {
        periodeSchliessen();
        m_periodeBeginnMs = beginn;
    }

    // ── `s_time` ist nicht Zierde, sondern der Dupe-Filter ──────────
    //
    // `msk144_decode.cpp:2397` setzt den Doppelten-Filter zurueck,
    // wenn `s_time_last != s_time` ODER `tsec` kleiner wird:
    //
    //     if ( s_time_last != s_time || tsec < tsec0_rtd_msk )
    //     { s_msglast=""; s_nsnrlast=-99; }
    //
    // Bliebe `s_time` leer, haengt der Rueckstellung allein an `tsec`
    // -- und die traegt, weil `s_istart` an jeder Periodengrenze auf
    // null geht. Es WUERDE also laufen. Aber: dieselbe Nachricht,
    // zweimal in derselben Periode knapp hintereinander, wird mit
    // Absicht einmal gemeldet, und `s_time` ist die Kennung, an der
    // MSHV die Periode wiedererkennt (`:2750` gibt sie sogar an die
    // Anzeige weiter, „for identif perood").
    //
    // Sich auf den Nebeneffekt zu verlassen, waere richtig aus dem
    // falschen Grund. Darum wird sie gesetzt.
    m_decoder->s_time = QDateTime::fromMSecsSinceEpoch(
        m_periodeBeginnMs, Qt::UTC).toString(QStringLiteral("hhmmss"));

    // Stereo -> Mono -> 12 kHz.
    QVector<float> mono(frames);
    for (int i = 0; i < frames; ++i) {
        mono[i] = 0.5f * (interleavedStereo[2 * i]
                          + interleavedStereo[2 * i + 1]);
    }
    for (int pos = 0; pos < frames; pos += kUmtastBlock) {
        const int n = std::min(kUmtastBlock, frames - pos);
        QVector<float> aus(n + 16);
        const int geschrieben = m_umtaster->processInto(
            mono.constData() + pos, n, aus.data(), aus.size());
        for (int i = 0; i < geschrieben; ++i) {
            if (m_laufend) {
                m_vorrat.append(aus[i]);
            } else {
                m_fenster.append(aus[i]);
            }
        }
    }

    if (m_laufend) { bloeckeAbarbeiten(); }
}

void Msk144Stream::bloeckeAbarbeiten()
{
    while (m_vorrat.size() >= kBlockProben) {
        blockGeben(m_vorrat.constData(), m_probenIndex);
        m_vorrat.remove(0, kBlockProben);
        m_probenIndex += kBlockProben;
    }
}

void Msk144Stream::blockGeben(const float* proben, qint64 probenIndex)
{
    if (m_decoder == nullptr) { return; }

    // Eine KOPIE, und 8192 groß. Beides nicht verhandelbar:
    //  * der Dekoder teilt die Proben an der Stelle durch `rms/2`,
    //  * und er nullt 7168..8191 selbst (`NZ` bis `NFFT1`).
    // Siehe Kopf von Msk144Stream.h und
    // tests/tst_msk144_decoder_laeuft.cpp.
    // Der Maßstab: ohne ihn öffnet das Tor `rms < 1.0` nie, und
    // nichts dekodiert. Siehe kProbenMassstab in Msk144Stream.h —
    // der gefährlichste Punkt der ganzen Verdrahtung, weil er
    // stumm zuschlägt.
    for (int i = 0; i < kBlockProben; ++i) {
        m_arbeit[i] = kProbenMassstab * double(proben[i]);
    }
    for (int i = kBlockProben; i < kPufferProben; ++i) {
        m_arbeit[i] = 0.0;
    }

    m_decoder->s_f_rtd = true;
    m_decoder->s_end_rtd = false;
    // `rpt_db_msk` = MSHVs `ss_msk144ms`: false ist das heutige
    // Format (77 Bit), true das alte "MSKMS". Longpath fährt das
    // heutige.
    m_decoder->msk_144_40_rtd(m_arbeit.data(), kBlockProben,
                              double(probenIndex), false);
}

void Msk144Stream::amStueckGeben()
{
    if (m_decoder == nullptr || m_fenster.isEmpty()) { return; }

    // Auch hier eine Kopie: der Dekoder verändert die Proben. Hier
    // reicht `npts` als Größe — das Nullen bis zur Zweierpotenz
    // passiert im komplexen Puffer, nicht in diesem.
    // Derselbe Maßstab wie beim laufenden Weg. Der Volldekoder
    // hätte ihn nicht nötig (er normiert selbst und hat kein
    // `rms < 1.0`-Tor), aber zwei verschiedene Maßstäbe im selben
    // Objekt wären eine Falle für den Nächsten.
    QVector<double> dat(m_fenster.size());
    for (int i = 0; i < m_fenster.size(); ++i) {
        dat[i] = kProbenMassstab * double(m_fenster[i]);
    }

    m_decoder->s_f_rtd = false;
    m_decoder->s_end_rtd = true;
    m_decoder->msk_144_40_decode(dat.data(), dat.size(), 0.0, false);
}

void Msk144Stream::periodeSchliessen()
{
    if (m_decoder == nullptr || m_periodeBeginnMs < 0) { return; }

    const QDateTime beginn =
        QDateTime::fromMSecsSinceEpoch(m_periodeBeginnMs, Qt::UTC);

    if (m_laufend) {
        // Der Rest, der keinen ganzen Block mehr füllt, wird NICHT
        // noch hineingegeben: `msk_144_40_rtd` liest immer 7168
        // Proben, ein halber Block wäre zur Hälfte alter Ton.
        m_decoder->s_end_rtd = true;
        // `EndRtdPeriod()` ruft MSHV nur beim alten Format
        // (`decoderms.cpp:2143`: `if (ss_msk144ms && s_f_rtd)`).
        // Beim heutigen also nicht — darum steht hier kein Aufruf.
    } else {
        amStueckGeben();
    }

    emit periodeVorbei(beginn, m_fundeInPeriode);

    m_fundeInPeriode = 0;
    m_probenIndex = 0;
    m_vorrat.clear();
    m_fenster.clear();
}

void Msk144Stream::zeileAufnehmen(const QStringList& felder)
{
    if (felder.size() < kFelderMindestens) {
        qCWarning(lcMsk144) << "MSK144: Zeile mit" << felder.size()
                            << "Feldern, erwartet" << kFelderMindestens;
        return;
    }

    Msk144Decode d;
    d.text = felder.at(kFeldNachricht).trimmed();
    if (d.text.isEmpty()) { return; }

    d.tSekunden = felder.at(kFeldZeit).toDouble();
    d.snrDb = felder.at(kFeldSnr).toInt();
    // Leer heißt „noch nicht bekannt", nicht „null": der Burst läuft
    // noch. Siehe die Tafel oben.
    d.dauerMs = felder.at(kFeldDauerMs).trimmed().toDouble();
    d.msRapport = felder.at(kFeldMsRapport).trimmed();

    // Feld 10 ist Kennung, Leerzeichen, Tonlage — ein Feld, zwei
    // Angaben. MSHV baut es so (`QString(ident)+" "+...`).
    const QString kennungUndTon = felder.at(kFeldKennungUndTon);
    const int luecke = kennungUndTon.indexOf(QLatin1Char(' '));
    if (luecke > 0) {
        d.kennung = kennungUndTon.left(luecke);
        d.freqHz = kennungUndTon.mid(luecke + 1).toDouble();
    } else {
        d.kennung = kennungUndTon;
    }

    ++m_fundeInPeriode;

    const QDateTime beginn = m_periodeBeginnMs >= 0
        ? QDateTime::fromMSecsSinceEpoch(m_periodeBeginnMs, Qt::UTC)
        : QDateTime::currentDateTimeUtc();

    qCInfo(lcMsk144).noquote()
        << QStringLiteral("MSK144: %1  %2 dB  %3 Hz  t=%4 s  [%5]")
               .arg(d.text).arg(d.snrDb).arg(d.freqHz, 0, 'f', 0)
               .arg(d.tSekunden, 0, 'f', 1).arg(d.kennung);

    emit zeileGefunden(d, beginn);
}

} // namespace Longpath
