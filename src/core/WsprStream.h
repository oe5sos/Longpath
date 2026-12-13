// SPDX-License-Identifier: GPL-3.0-or-later
//
// Longpath - WsprStream: der Fenster-Sammler fuer WSPR.
//
// Wie Ft8Stream, nur mit zwei Minuten: WSPR beginnt auf jeder GERADEN
// UTC-Minute und dauert 110,6 s. Der Ton kommt als Stereo mit 48 kHz
// (AudioEngine::setWsprTap), wird gemischt und auf 12 kHz gebracht.
// Die Uhr ist austauschbar -- der Pruefstand setzt sie und laesst die
// Zeit springen, statt zwei Minuten zu warten.
//
// Ein Fenster wird nur abgeliefert, wenn es VOLL ist: der Ton muss in
// den ersten Sekunden begonnen haben und darf keine grosse Luecke
// haben. Ein halbes Fenster dekodiert nichts und sieht aus wie ein
// toter Dekoder; lieber keins als ein falsches.
//
// Modification history (Longpath):
//   2026-12-13 -- Angelegt von Ralph Martin Fischer (OE5SOS),
//                 AI-assisted implementation via Anthropic Claude.

#pragma once

#include <QDateTime>
#include <QObject>
#include <QVector>

#include <functional>
#include <memory>

namespace Longpath {

class Resampler;

class WsprStream : public QObject {
    Q_OBJECT
public:
    explicit WsprStream(QObject* parent = nullptr);
    ~WsprStream() override;

    static constexpr qint64 kSlotMs      = 120000;       ///< zwei Minuten
    static constexpr int    kSampleRate  = 12000;
    static constexpr int    kSlotSamples = 114 * 12000;  ///< was wsprd liest
    /// So viel muss mindestens da sein, sonst entfaellt das Fenster.
    static constexpr int    kMinSamples  = 110 * 12000;
    /// Beginnt der Ton spaeter als das nach der Grenze, ist das Fenster
    /// nicht mehr zu retten (WSPR sendet ab ~1 s, dauert 110,6 s).
    static constexpr qint64 kMaxSpaetMs  = 5000;

    void setClock(std::function<qint64()> utcMs);

    /// Stereo, 48 kHz, wie der CW-Abgriff.
    void feedAudio(const float* interleavedStereo, int frames);

    /// Nur nach der Uhr sehen (Grenze ueberschritten, auch ohne Ton).
    void poll();

    /// Alles verwerfen, das naechste Fenster beginnt an der Grenze.
    void reset();

    /// 0..1 im laufenden Fenster, -1 wenn keins laeuft.
    double fortschritt() const;
    /// Sekunden bis zur naechsten Grenze.
    int sekundenBisGrenze() const;
    /// Ist das laufende Fenster noch brauchbar?
    bool fensterGueltig() const { return m_gueltig; }

signals:
    /// Ein volles Fenster: 114 s bei 12 kHz, `start` = gerade Minute UTC.
    void slotReady(const QVector<float>& proben, const QDateTime& startUtc);
    /// Ein Fenster ging zu Ende, war aber nicht brauchbar.
    void slotVerworfen(const QDateTime& startUtc, const QString& grund);

private:
    void schliesse(qint64 neuerBeginn);

    std::function<qint64()> m_uhr;
    std::unique_ptr<Resampler> m_umtaster;
    QVector<float> m_fenster;
    qint64 m_beginnMs{-1};
    qint64 m_letzterTonMs{-1};
    bool   m_gueltig{false};
};

} // namespace Longpath
