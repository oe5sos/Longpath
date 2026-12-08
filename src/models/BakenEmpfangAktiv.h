#pragma once

// =================================================================
// src/models/BakenEmpfangAktiv.h  (Longpath)
// =================================================================
// no-port-check: Longpath-eigen.
//
// Der Bakenmonitor auf der EIGENEN Scheibe (ANAN und Verwandte, die keinen
// zweiten Empfaenger in Longpath haben).
//
// Waehrend er sie hat: USB mit der Bake bei 1500 Hz, ohne Rauschminderung,
// ANF (der naehme gerade den Bakenton weg), APF, RIT und Rauschsperre.
// Beim Beenden kommt alles zurueck -- ausser dem, was inzwischen jemand
// anderes verstellt hat: das bleibt, wie er es wollte.
//
// Nie senden: RadioModel haelt die Leihe, weist den Sendewunsch ab und
// holt die Scheibe dabei zurueck (MoxCheck, TUNE); ebenso vor Bandwechsel,
// Speicherabruf und Trennen.  Solange ist sie vom Bandspeicher
// ausgenommen.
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

#include <QPointer>

#include <functional>
#include <vector>

namespace Longpath {

class SliceModel;

struct BakenAktivZugang {
    std::function<SliceModel*()> scheibe;                    ///< aktive Scheibe
    std::function<QString()> kannNicht;                      ///< leer = geht
    std::function<void(AudioTapRing*, int)> abgriff;         ///< nullptr = aus
    std::function<void(int, std::function<void()>)> leihe;   ///< -1 = zurueck
    std::function<bool()> sendet;
};

class BakenEmpfangAktiv : public BakenEmpfang {
public:
    static constexpr double kTonHz = 1500.0;
    static constexpr int kFilterVonHz = 800;
    static constexpr int kFilterBisHz = 2200;
    static constexpr int kRingWerte = 48000 * 2 * 4;     ///< 4 s stereo

    explicit BakenEmpfangAktiv(BakenAktivZugang zugang);
    ~BakenEmpfangAktiv() override;

    bool beginne(QString* warum) override;
    void stimme(double traegerHz) override;
    double tonHz() const override { return kTonHz; }
    int liesTon(float* mono, int hoechstens) override;
    bool sendet() const override;
    QString abbruchGrund() const override;
    QString name() const override;
    void beende() override;

private:
    struct Stand {
        double frequenz{0.0};
        int betriebsart{0};
        int filterVon{0};
        int filterBis{0};
        int rauschminderung{0};
        bool anf{false};
        bool apf{false};
        bool rit{false};
        bool ssql{false};
        bool amsq{false};
        bool fmsq{false};
    };

    static Stand lies(const SliceModel& s);
    void gibZurueck();

    BakenAktivZugang m_zugang;
    AudioTapRing m_ring{kRingWerte};
    std::vector<float> m_stereo;
    QPointer<SliceModel> m_scheibe;
    Stand m_vorher;
    Stand m_gestellt;
    bool m_haelt{false};
    QString m_grund;      ///< warum die Scheibe schon zurueck ist
};

} // namespace Longpath
