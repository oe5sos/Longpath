#pragma once

// =================================================================
// src/core/BakenEmpfangZweit.h  (Longpath)
// =================================================================
// no-port-check: Longpath-eigen.
//
// Der Bakenmonitor auf einem ZWEITEN Empfaenger: an der FLEX die
// Lauschscheibe (core/FlexLauschscheibe.h), die FT8 fuer sein zweites
// Band benutzt.  Sie hoert nur, sie ist stumm, sie sendet nie, und die
// Scheibe des Betreibers bleibt, wo sie ist -- darum muss beim Beenden
// nichts wiederhergestellt werden ausser: die zweite Scheibe weg.
//
// Es gibt (an der FLEX-8400) nur eine.  Belegt FT8 sie, faengt der
// Monitor nicht an; nimmt FT8 sie ihm mitten im Lauf, hoert er auf und
// laesst alles so, wie FT8 es gestellt hat.
//
// Abgestimmt wird in DIGU mit dem Traeger bei 1500 Hz im Ton -- die
// Mitte des DIGU-Filters der FLEX.
//
// =================================================================
// Modification history (Longpath):
//   2026-12-08 — Original fuer Longpath von Martin Fischer (OE5SOS),
//                 KI-gestuetzt ueber Anthropic Claude.
//   2026-12-08 — Name fuers Protokoll.  Martin Fischer (OE5SOS),
//                 KI-gestuetzt ueber Anthropic Claude.
// =================================================================

#include "core/Bakenmonitor.h"
#include "core/audio/AudioTapRing.h"

#include <functional>
#include <vector>

namespace Longpath {

/// Was der zweite Empfaenger vom Geraet braucht.  Die Verdrahtung auf
/// RadioModel steht in models/BakenZugang.h.
struct BakenZweitZugang {
    /// Hat das Geraet einen weiteren Empfaenger?
    std::function<bool()> kann;
    /// Worauf er gerade stehen SOLL (Wahlfrequenz), 0 = frei.
    std::function<double()> wunschHz;
    /// Dort lauschen; 0 gibt ihn frei.  false: das Geraet kann es nicht.
    std::function<bool(double hz)> setze;
    /// Seinen Ton in diesen Ring schreiben (48 kHz, Stereo verschraenkt);
    /// nullptr: nicht mehr.
    std::function<void(AudioTapRing*)> abgriff;
    std::function<bool()> sendet;
};

class BakenEmpfangZweit : public BakenEmpfang {
public:
    static constexpr double kTonHz = 1500.0;
    /// Vier Sekunden Stereo -- weit mehr, als zwischen zwei Takten anfaellt.
    static constexpr int kRingWerte = 48000 * 2 * 4;

    explicit BakenEmpfangZweit(BakenZweitZugang zugang);
    ~BakenEmpfangZweit() override;

    bool beginne(QString* warum) override;
    void stimme(double traegerHz) override;
    double tonHz() const override { return kTonHz; }
    int liesTon(float* mono, int hoechstens) override;
    bool sendet() const override;
    QString abbruchGrund() const override;
    QString name() const override { return QStringLiteral("zweiter Empfaenger"); }
    void beende() override;

private:
    /// Steht der zweite Empfaenger noch so, wie wir ihn gestellt haben?
    bool gehoertUnsNoch() const;

    BakenZweitZugang m_zugang;
    AudioTapRing m_ring{kRingWerte};
    std::vector<float> m_stereo;
    bool m_belegt{false};
    double m_wunsch{0.0};
    bool m_abgelehnt{false};
};

} // namespace Longpath
