// SPDX-License-Identifier: GPL-3.0-or-later
//
// Longpath - PskDecoder: BPSK31 / BPSK63 empfangen (nur Dekodieren).
//
// Longpath-eigen, nach der oeffentlichen Beschreibung von G3PLX
// („PSK31 Fundamentals"): differentielle BPSK, Bit 1 = Phase bleibt,
// Bit 0 = Phase dreht um 180 Grad, Zeichen im Varicode, Trenner „00".
// Kein fremder Quelltext.
//
// Der Weg: Eingang 12 kHz mono -> Mischer auf die gewaehlte Tonlage ->
// Summe ueber drei Proben (4 kHz) -> Tiefpass (257 Taps, Grenze = die
// Schrittrate) mit Abtastung auf 16 Proben je Symbol -> Taktsuche am
// Minimum der Huellkurve (an der Symbolgrenze geht die Amplitude bei
// einer Phasenumkehr durch null) -> Differenz zweier Symbolwerte ->
// Bit -> Varicode.
//
// Nachfuehrung (AFC): die Phasendrehung je Symbol nach der Entscheidung
// ist ein Mass fuer die Frequenzabweichung; sie wird langsam
// nachgezogen, nie weiter als kAfcBereichHz von der gewaehlten Lage.
//
// Rauschsperre: gedruckt wird nur, solange das Verhaeltnis von
// Nutzanteil zu Querkomponente der Differenzen hoch genug ist.
//
// Modification history (Longpath):
//   2026-12-13 -- Angelegt von Ralph Martin Fischer (OE5SOS),
//                 AI-assisted implementation via Anthropic Claude.

#pragma once

#include <QObject>
#include <QString>
#include <QVector>

#include <complex>

namespace Longpath {

class PskDecoder : public QObject {
    Q_OBJECT
public:
    enum class Mode { Psk31, Psk63 };

    static constexpr int    kSampleRate    = 12000;
    static constexpr double kAfcBereichHz  = 30.0;

    explicit PskDecoder(QObject* parent = nullptr);

    void setMode(Mode m);
    Mode mode() const { return m_mode; }
    double baud() const { return m_mode == Mode::Psk31 ? 31.25 : 62.5; }

    /// Gewaehlte Tonlage in Hz (Mitte der Spur).
    void setCenterHz(double hz);
    double centerHz() const { return m_mitteHz; }
    /// Tonlage, auf die die Nachfuehrung gerade steht.
    double trackedHz() const { return m_nachfuehrungHz; }

    void setAfc(bool an) { m_afc = an; }
    bool afc() const { return m_afc; }

    /// 0..100. 0 schaltet die Sperre aus; hoeher heisst: mehr Abstand
    /// zum Rauschen noetig, bevor etwas gedruckt wird.
    void setSquelch(int stufe);
    int  squelch() const { return m_sperre; }

    /// Eingang: 12 kHz, mono.
    void feed(const float* proben, int n);

    /// Guete (Nutz- zu Querkomponente): ~1 im Rauschen, deutlich mehr
    /// bei einem Signal.
    double quality() const { return m_guete; }
    bool   locked() const { return m_verriegelt; }

    void reset();

signals:
    /// Neu dekodierter Text (Ausschnitte, in Eingangsreihenfolge).
    void textDecoded(const QString& text);

private:
    void baueFilter();
    void verarbeiteBin(std::complex<double> b);
    void verarbeiteSymbol(std::complex<double> z);
    double schwelle() const;

    Mode   m_mode{Mode::Psk31};
    double m_mitteHz{1000.0};
    double m_nachfuehrungHz{1000.0};
    bool   m_afc{true};
    int    m_sperre{40};

    // Mischer und Summe ueber drei Proben.
    double m_phase{0.0};
    std::complex<double> m_summe{0.0, 0.0};
    int    m_summeZahl{0};

    // Tiefpass mit Abtastung (Eingang 4 kHz).
    QVector<double> m_taps;
    QVector<std::complex<double>> m_verlauf;   // Ringpuffer
    int m_verlaufPos{0};
    int m_abtastTeiler{8};
    int m_abtastZaehler{0};

    // Symbol-Takt: 16 Bins je Symbol.
    static constexpr int kBins = 16;
    double m_huelle[kBins]{};
    int    m_bin{0};
    int    m_mittePhase{8};
    std::complex<double> m_letzteBins[3]{};

    // Entscheider.
    std::complex<double> m_vorher{0.0, 0.0};
    bool   m_hatVorher{false};
    double m_nutz{0.0};
    double m_quer{1e-12};
    double m_magMittel{0.0};
    double m_guete{0.0};
    bool   m_verriegelt{false};
    quint32 m_code{0};
    qint64 m_symbole{0};
};

} // namespace Longpath
