#pragma once

// =================================================================
// tests/BakenNachbildung.h  (Longpath)
// =================================================================
// no-port-check: Longpath-eigen.
//
// Ein Empfaenger ohne Geraet fuer die Pruefstaende des Bakenmonitors: er
// „sendet" die Baken nach dem Plan auf der eingestellten Frequenz.
//
// =================================================================
// Modification history (Longpath):
//   2026-12-08 — Original fuer Longpath von Martin Fischer (OE5SOS),
//                 KI-gestuetzt ueber Anthropic Claude.
// =================================================================

#include "core/Bakenmonitor.h"
#include "core/Bakenplan.h"

#include <QDateTime>
#include <QHash>
#include <QTimeZone>

#include <cmath>
#include <numbers>
#include <random>

namespace Longpath::Pruefung {

class Nachbildung : public BakenEmpfang {
public:
    qint64* uhr{nullptr};
    int laufzeitMs{250};
    /// Welche Baken man „hoert": Rufzeichen -> dB in 500 Hz (100 W).
    QHash<QString, double> hoerbar;
    bool tx{false};
    bool stumm{false};
    bool nimmtNicht{false};
    QString verloren;

    int beginnAnzahl{0};
    int endeAnzahl{0};
    QVector<QPair<qint64, double>> gestimmt;

    bool beginne(QString* warum) override
    {
        if (nimmtNicht) {
            if (warum) { *warum = QStringLiteral("belegt"); }
            return false;
        }
        ++beginnAnzahl;
        m_bisProbe = *uhr * 48;
        return true;
    }
    void stimme(double hz) override
    {
        m_traeger = hz;
        gestimmt.append({*uhr, hz});
    }
    double tonHz() const override { return 1000.0; }
    bool sendet() const override { return tx; }
    QString abbruchGrund() const override { return verloren; }
    void beende() override { ++endeAnzahl; }

    int liesTon(float* mono, int hoechstens) override
    {
        const qint64 jetzt = *uhr * 48;
        if (stumm) { m_bisProbe = jetzt; return 0; }
        const int n = static_cast<int>(std::min<qint64>(hoechstens, jetzt - m_bisProbe));
        if (n <= 0) { return 0; }
        for (int i = 0; i < n; ++i) {
            const qint64 probe = m_bisProbe + i;
            mono[i] = m_rauschen(m_zufall) + signal(probe);
        }
        m_bisProbe += n;
        return n;
    }

private:
    float signal(qint64 probe)
    {
        const qint64 gesendetMs = probe / 48 - laufzeitMs;
        const qint64 ms1 = gesendetMs;
        if (ms1 != m_msGemerkt) {
            m_msGemerkt = ms1;
            m_amplitude = 0.0;
            int band = -1;
            for (int b = 0; b < Bakenplan::kBaender; ++b) {
                if (std::abs(Bakenplan::kFrequenzHz[size_t(b)] - m_traeger) < 1.0) { band = b; }
            }
            if (band >= 0) {
                const int bake = Bakenplan::bakeImSlot(
                    Bakenplan::slotImZyklus(ms1), band);
                const QString call =
                    QString::fromLatin1(Bakenplan::baken()[size_t(bake)].call);
                if (hoerbar.contains(call)) {
                    const int imSlot = static_cast<int>(ms1 - Bakenplan::slotBeginnMs(ms1));
                    double daempfung = 0.0;
                    bool unten = false;
                    for (const Bakenplan::Taste& t : Bakenplan::rufzeichenElemente(call)) {
                        unten = unten || (imSlot >= t.vonMs && imSlot < t.bisMs);
                    }
                    const auto striche = Bakenplan::striche(call);
                    for (int k = 0; k < Bakenplan::kStriche; ++k) {
                        if (imSlot >= striche[size_t(k)].vonMs && imSlot < striche[size_t(k)].bisMs) {
                            unten = true;
                            daempfung = -10.0 * k;
                        }
                    }
                    if (unten) {
                        const double n500 = 0.01 * 500.0 / 24000.0;
                        m_amplitude = std::sqrt(2.0 * n500 * std::pow(
                            10.0, (hoerbar.value(call) + daempfung) / 10.0));
                    }
                }
            }
        }
        if (m_amplitude == 0.0) { return 0.0f; }
        return static_cast<float>(
            m_amplitude * std::sin(2.0 * std::numbers::pi * 1000.0 * (probe % 48000) / 48000.0));
    }

    std::mt19937 m_zufall{7};
    std::normal_distribution<float> m_rauschen{0.0f, 0.1f};
    qint64 m_bisProbe{0};
    qint64 m_msGemerkt{-1};
    double m_amplitude{0.0};
    double m_traeger{0.0};
};

inline qint64 zeit(int stunde, int minute, int sekunde, int ms = 0)
{
    return QDateTime(QDate(2026, 12, 8), QTime(stunde, minute, sekunde, ms),
                     QTimeZone::UTC).toMSecsSinceEpoch();
}

} // namespace Longpath::Pruefung
