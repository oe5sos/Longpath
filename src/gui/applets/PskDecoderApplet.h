// SPDX-License-Identifier: GPL-3.0-or-later
//
// Longpath - PskDecoderApplet: PSK31/PSK63-Empfang (nur Dekodieren).
//
// Longpath-eigen. Liest den Ton der Scheibe (eigener Audio-Abgriff),
// bringt ihn auf 12 kHz mono und gibt ihn dem PskDecoder. Es SENDET
// nichts und meldet nichts ins Netz.
//
// Modification history (Longpath):
//   2026-12-13 -- Angelegt von Ralph Martin Fischer (OE5SOS),
//                 AI-assisted implementation via Anthropic Claude.

#pragma once

#include "AppletWidget.h"

#include <QPointer>

#include <memory>

class QCheckBox;
class QComboBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QSlider;
class QSpinBox;
class QTimer;

namespace Longpath {

class AudioTapRing;
class Mono12k;
class PskDecoder;
class PskSucher;
class SliceModel;

class PskDecoderApplet : public AppletWidget {
    Q_OBJECT
public:
    explicit PskDecoderApplet(RadioModel* model, QWidget* parent = nullptr);
    ~PskDecoderApplet() override;

    QString appletId()    const override { return QStringLiteral("PskDecoder"); }
    QString appletTitle() const override { return QStringLiteral("PSK Decoder"); }
    void    syncFromModel() override;

    void setSlice(SliceModel* slice);

#ifdef LONGPATH_BUILD_TESTS
    PskDecoder*     decoderForTest() const { return m_decoder; }
    QPlainTextEdit* textForTest() const { return m_text; }
    QComboBox*      modeForTest() const { return m_modus; }
    QSpinBox*       toneForTest() const { return m_ton; }
    QPushButton*    autoForTest() const { return m_autoKnopf; }
    void feedForTest(const float* stereo, int frames) { fuettere(stereo, frames); }
#endif

signals:
    // Fuer die App ueber TCI (2026-12-13): jeder dekodierte Text, wie er
    // ins Feld kommt, und die Statuszeile, wenn sie sich aendert.
    void textGezeigt(const QString& text);
    void statusGezeigt(const QString& status);

protected:
    void showEvent(QShowEvent* e) override;
    void hideEvent(QHideEvent* e) override;

private:
    void buildUI();
    void pumpe();
    void fuettere(const float* stereo, int frames);
    void updateAudioTap();
    void aktualisiereStatus();
    void setzeStatusText();
    QString m_gemeldeterStatus;
    void speichere();
    // Automatische Suche (2026-12-13): je halbe Sekunde Eingangszeit.
    void pruefeSuche();
    void springeAuf(double hz);
    bool aufPskFrequenz();
    // Frequenz selbst suchen (2026-12-13, Martin: „die frequenzen muss
    // sich der decoder schon selbst suchen"). geschuetzt: eine FT8/FT4/
    // FT2/WSPR-Stelle bleibt stehen.
    void folgeFrequenz(bool geschuetzt);
    QMetaObject::Connection m_freqVerbindung;
    int    m_letztesBand{-1};
    qint64 m_erstellt{0};

    QPointer<SliceModel> m_slice;
    PskDecoder* m_decoder{nullptr};
    std::unique_ptr<Mono12k> m_mono;
    std::unique_ptr<PskSucher> m_sucher;
    QPushButton* m_autoKnopf{nullptr};
    QPushButton* m_freqKnopf{nullptr};
    qint64 m_probenSeitPruefung{0};
    double m_zeitSek{0.0};          // Eingangszeit, nicht Wanduhr
    double m_seitSprungSek{0.0};
    double m_unverriegeltSek{0.0};
    bool   m_hatteSignal{false};
    int    m_spuren{0};
    QVector<QPair<double, double>> m_versucht;   // (Hz, Zeit)
    std::unique_ptr<AudioTapRing> m_tapRing;
    QTimer* m_pumpTimer{nullptr};
    bool m_aktiv{false};

    QLabel*         m_status{nullptr};
    QPlainTextEdit* m_text{nullptr};
    QComboBox*      m_modus{nullptr};
    QSpinBox*       m_ton{nullptr};
    QPushButton*    m_afcKnopf{nullptr};
    QSlider*        m_sperre{nullptr};
    QPushButton*    m_leerKnopf{nullptr};
};

} // namespace Longpath
