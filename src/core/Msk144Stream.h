// =================================================================
// src/core/Msk144Stream.h  (Longpath)
// =================================================================
//
// Der Takt für MSK144. Nimmt den Ton vom Abgriff, taktet auf 12 kHz
// um und gibt ihn dem Dekoder — **nicht** fensterweise wie bei FT8,
// sondern alle 0,597 s.
//
// ── Warum nicht Ft8Stream ───────────────────────────────────────────
//
// `Ft8Stream` sammelt ein ganzes 15-s-Fenster und dekodiert am Ende.
// Für FT8 ist das richtig: eine FT8-Aussendung dauert 12,6 s, sie ist
// erst am Fensterende vollständig.
//
// Ein Meteor-Burst dauert **Bruchteile einer Sekunde**. Auf das
// Fensterende zu warten heißt bei MSK144 nicht „später melden",
// sondern den Burst verpassen: er ist dann einer von 180 000 Proben,
// und die Mittelung über das ganze Fenster zieht ihn unter das
// Rauschen. Darum hat MSHVs Dekoder einen zweiten Eingang,
// `msk_144_40_rtd`, der **während** der Periode läuft.
//
// ── Die Blockgröße ist keine Wahl ───────────────────────────────────
//
// `msk_144_40_rtd` liest fest **7168** Proben (`NZ`,
// `msk144_decode.cpp:2319`) und nullt danach bis **8192** (`NFFT1`,
// `:2428`) — den zweiten Parameter ignoriert es ganz (die Signatur
// hat dort keinen Namen). Also:
//
// | | |
// | --- | --- |
// | gültige Proben je Block | **7168** |
// | Puffer muss groß sein | **8192** |
// | Blockdauer bei 12 kHz | **0,5973 s** |
//
// Wer nur 7168 hergibt, schreibt 1024 doubles in fremden Speicher.
// Nachgemessen in `tests/tst_msk144_decoder_laeuft.cpp`.
//
// Und: der Dekoder **teilt die Proben an der Stelle durch `rms/2`**.
// Der Block muss also eine Kopie sein, nie der Ring selbst.
//
// ── Entweder laufend oder am Stück, nicht beides ────────────────────
//
// MSHV entscheidet mit `s_f_rtd` (`decoderms.cpp:2057-2058`):
// laufend ODER am Stück, nie beides. Das ist übernommen, und zwar
// bewusst: beides zusammen kostet doppelt Rechenzeit und erzeugt
// jede Zeile zweimal. Longpaths Vorgabe ist **laufend** — für
// Meteorscatter ist der andere Weg nutzlos.
//
// Am Stück bleibt für zwei Fälle: eine Aufnahme nachträglich
// durchsehen, und ein Prüfstand, der ein ganzes Fenster auf einmal
// hineingibt.
//
// =================================================================
// Modification history (Longpath):
//   2026-11-05 — Original for Longpath by Martin Fischer (OE5SOS),
//                 AI-assisted via Anthropic Claude (Claude Code).
// =================================================================

#pragma once

#include <QDateTime>
#include <QObject>
#include <QStringList>
#include <QVector>

#include <functional>
#include <memory>

#include "msk144_decoder.h"

namespace Longpath {

class Resampler;

/// Eine gemeldete MSK144-Zeile, so wie sie ins Fenster kommt.
struct Msk144Decode
{
    QString text;        ///< die Nachricht
    double tSekunden{0}; ///< Zeit innerhalb der Periode
    double freqHz{0};    ///< Tonlage
    int snrDb{0};
    /// Länge des Bursts in ms, auf 20 ms gerundet, mindestens 72
    /// (= ein Rahmen). **0 heißt „noch nicht bekannt"** — der
    /// Dekoder meldet dieselbe Zeile ein zweites Mal, sobald der
    /// Burst vorbei ist. Siehe die Feldtafel in Msk144Stream.cpp.
    double dauerMs{0};
    /// Der klassische MS-Rapport („26" … „59"): Zehner = Dauer,
    /// Einer = Stärke. Leer, bis der Burst vorbei ist.
    QString msRapport;
    QString kennung;     ///< MSHVs `ident`: '*' normal, '#' MSK40, '$' Freitext, '^' tief
};

/// Der Takt für MSK144: Ton herein, Zeilen heraus.
class Msk144Stream : public QObject
{
    Q_OBJECT

public:
    /// 12 kHz, wie `DEC_SAMPLE_RATE` im Dekoder.
    static constexpr int kAbtastrate = 12000;

    /// `NZ` aus `msk144_decode.cpp:2319` — fest, nicht wählbar.
    static constexpr int kBlockProben = 7168;

    /// `NFFT1` aus derselben Stelle. Der Puffer muss so groß sein,
    /// weil der Dekoder 7168..8191 selbst nullt.
    static constexpr int kPufferProben = 8192;

    /// Die Periode. MSK144 läuft in 15-s-Folgen.
    static constexpr int kPeriodeMs = 15000;

    // ── Der Maßstab der Proben. **Hierauf hängt alles.** ───────────
    //
    // `msk144_decode.cpp:2419`, im laufenden Dekoder:
    //
    //     rms = sqrt(dot_product(dat,dat,NZ)/NZ);
    //     if (rms < 1.0) goto end;
    //
    // Der laufende Weg gibt bei einem RMS unter **1,0** auf — ohne
    // Meldung, ohne Spur im Log. Longpaths Ton läuft von −1 bis +1,
    // der RMS eines Vollaussteuerungssignals liegt also bei etwa
    // 0,5. **Damit dekodiert nie etwas, und es sieht aus wie „keine
    // Station".**
    //
    // Gemessen am 2026-11-05: eine selbst erzeugte Aussendung,
    // 27 Kombinationen aus Versatz, Rahmenzahl und Suchtiefe —
    // ungeskaliert **0 von 27**, geskaliert **27 von 27**. Der
    // Volldekoder las sie in beiden Fällen, weil er kein solches
    // Tor hat (`:2781` normiert und prüft nur auf null).
    //
    // Der Maßstab ist nicht erfunden, sondern MSHVs eigener:
    // `decoderms.cpp:2697` füllt seinen Puffer mit
    //
    //     static_dat0[i] = (double)raw_in_s[i] * 0.000390625;
    //                                            // = 1/2560, von 24 Bit
    //
    // Also läuft MSHVs Ton bis 8388607/2560 ≈ 3277. Das ist der
    // Faktor, mit dem Longpaths ±1 auf MSHVs Maßstab kommt.
    static constexpr double kProbenMassstab = 8388607.0 / 2560.0;

    explicit Msk144Stream(QObject* parent = nullptr);
    ~Msk144Stream() override;

    /// Den Dekoder setzen. Ohne ihn verwirft der Takt den Ton.
    /// `decoder` gehört dem Aufrufer und muss länger leben.
    void setzeDekoder(Msk144Decoder* decoder);

    /// Die Uhr, austauschbar für den Prüfstand (UTC in ms).
    void setClock(std::function<qint64()> utcMs) { m_uhr = std::move(utcMs); }

    /// Laufend (Vorgabe) oder am Stück. Siehe Kopf.
    void setzeLaufend(bool laufend);
    bool laufend() const { return m_laufend; }

    /// Ton vom Abgriff, 48 kHz, Stereo verschränkt.
    void feedAudio(const float* interleavedStereo, int frames);

    /// Wie viele 12-kHz-Proben auf den nächsten Block warten. Nur
    /// für Anzeige und Prüfstand.
    int gepufferteProben() const { return m_vorrat.size(); }

    /// Die laufende Periode von Hand schließen — beim Abschalten
    /// und im Prüfstand.
    void periodeSchliessen();

signals:
    /// Eine Zeile, sobald sie da ist. Bei MSK144 kommt die MITTEN in
    /// der Periode, nicht an ihrem Ende — darum ein eigenes Signal
    /// je Zeile und keine Liste am Schluss.
    void zeileGefunden(const Longpath::Msk144Decode& zeile,
                       const QDateTime& periodenBeginn);

    /// Eine Periode ist vorbei. Wird AUCH ohne Fund gemeldet: ein
    /// stiller Dekoder und eine stille Periode sehen sonst gleich
    /// aus, und genau diese Verwechslung hat bei FT8 schon Stunden
    /// gekostet (siehe Ft8Stream).
    void periodeVorbei(const QDateTime& periodenBeginn, int funde);

private:
    /// Die Senke, die der Dekoder bedient; sie gibt die Zeilen an
    /// dieses Objekt weiter.
    class Senke;

    void zeileAufnehmen(const QStringList& felder);
    void bloeckeAbarbeiten();
    void blockGeben(const float* proben, qint64 probenIndex);
    void amStueckGeben();

    std::function<qint64()> m_uhr;
    std::unique_ptr<Resampler> m_umtaster;
    std::unique_ptr<Senke> m_senke;
    Msk144Decoder* m_decoder{nullptr};

    bool m_laufend{true};

    /// 12-kHz-Proben, die noch keinen Block gefüllt haben.
    QVector<float> m_vorrat;

    /// Das ganze Fenster — nur für den Weg „am Stück".
    QVector<float> m_fenster;

    /// Arbeitspuffer, 8192 double. Einmal belegt, nicht je Block:
    /// der Dekoder läuft alle 0,6 s, und eine Speicheranforderung in
    /// diesem Takt ist unnötig.
    QVector<double> m_arbeit;

    qint64 m_periodeBeginnMs{-1};
    /// Probenindex innerhalb der Periode — das `s_istart` des
    /// Dekoders.
    qint64 m_probenIndex{0};
    int m_fundeInPeriode{0};
};

} // namespace Longpath
