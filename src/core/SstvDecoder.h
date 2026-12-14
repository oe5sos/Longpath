// SPDX-License-Identifier: GPL-3.0-or-later
//
// Longpath - SstvDecoder: SSTV empfangen (Martin 1/2, Scottie 1/2/DX,
// Robot 36/72, PD 50/90/120/180). Nur Dekodieren.
//
// Longpath-eigen. Kein fremder Quelltext: slowrx (windytan) ist nicht
// uebernommen; die Zeiten und VIS-Kennungen stammen aus den
// oeffentlich beschriebenen Betriebsarten (VIS-Kopf, Zeilenaufbau).
//
// Der Weg: 12 kHz mono -> auf 1700 Hz gemischt, tiefpassgefiltert ->
// Momentanfrequenz aus der Phasenaenderung -> VIS-Suche (Leitton 1900,
// Pause 1200, Leitton, Startbit, 8 Bits) -> je Zeile an den
// Synchronimpuls (1200 Hz) angelehnt, Bildpunkte aus der mittleren
// Frequenz ueber die Punktdauer (1500 Hz schwarz, 2300 Hz weiss).
//
// Modification history (Longpath):
//   2026-12-13 -- Angelegt von Ralph Martin Fischer (OE5SOS),
//                 AI-assisted implementation via Anthropic Claude.

#pragma once

#include <QImage>
#include <QObject>
#include <QString>
#include <QVector>

#include <complex>

namespace Longpath {

struct SstvMode {
    enum class Family { Martin, Scottie, Robot36, Robot72, Pd };
    int     vis{0};
    QString name;
    Family  family{Family::Martin};
    int     width{320};
    int     height{256};
    double  scanMs{0.0};         ///< Dauer einer Farb-/Helligkeitszeile
    double  lineMs{0.0};         ///< Dauer einer Zeile (PD: eines Bildpaars)
};

class SstvDecoder : public QObject {
    Q_OBJECT
public:
    static constexpr int kSampleRate = 12000;

    explicit SstvDecoder(QObject* parent = nullptr);

    static const QVector<SstvMode>& modes();
    static const SstvMode* modeForVis(int vis);

    /// Eingang: 12 kHz mono.
    void feed(const float* proben, int n);
    void reset();

    bool receiving() const { return m_zustand == Zustand::Bild; }
    int  linesDone() const { return m_zeile; }

signals:
    void modeDetected(const QString& name, int width, int height);
    /// Eine Bildzeile ist fertig (bei PD/Robot36 immer zwei auf einmal).
    void lineDecoded(int row);
    /// Das Bild (ganz oder, bei Abbruch, teilweise) -- `complete` sagt welches.
    void imageFinished(const QImage& bild, const QString& modeName, bool complete);

private:
    enum class Zustand { Suche, VisWarten, Bild };
    void verarbeiteBloecke();
    void blockKlasse(double mittel, qint64 blockNr);
    void pruefeVisMuster();
    void liesVis();
    bool zeileAbarbeiten();
    void beende(bool vollstaendig);
    void trimme();

    // Hilfen auf dem Frequenzstrom
    double f(qint64 abs) const;
    double mitteleUeber(double von, double bis) const;     ///< absolute Probennummern
    double suchSync(double erwartet, double fenster, double syncDauer, bool vomEnde = false) const;
    void   leseScan(double start, double dauer, int breite, QVector<float>& aus) const;

    // Demodulator
    QVector<double> m_taps;
    QVector<std::complex<double>> m_verlauf;
    int  m_verlaufPos{0};
    double m_loPhase{0.0};
    std::complex<double> m_vorher{1.0, 0.0};

    // Frequenzstrom
    QVector<float> m_f;
    qint64 m_base{0};          ///< absolute Nummer von m_f[0]
    qint64 m_naechster{0};     ///< absolute Nummer der naechsten Probe

    // VIS-Suche (1-ms-Bloecke)
    qint64 m_blockNr{0};
    qint64 m_naechsterBlock{0};
    struct Lauf { int klasse; qint64 start; qint64 laenge; };
    QVector<Lauf> m_laeufe;    ///< die letzten abgeschlossenen/laufenden Laeufe
    int  m_aktKlasse{-1};
    int  m_ausreisser{0};
    int  m_wartKlasse{-1};
    qint64 m_wartStart{0};

    Zustand m_zustand{Zustand::Suche};
    qint64  m_visStart{0};     ///< Probe, an der das Startbit begann

    // Bild
    const SstvMode* m_modus{nullptr};
    QImage m_bild;
    double m_zeilenStart{0.0}; ///< absolut, geschaetzt
    int    m_zeile{0};
    int    m_ohneSync{0};
    QVector<float> m_puffer[4];
};

} // namespace Longpath
