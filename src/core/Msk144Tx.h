// =================================================================
// src/core/Msk144Tx.h  (Longpath)
// =================================================================
//
// Die Sendequelle für MSK144.
//
// ── Der eine Unterschied zu FT8 ─────────────────────────────────────
//
// `Ft8TxSource` baut **eine** Kurve von 12,6 s und spielt sie
// einmal ab. MSK144 baut **einen Rahmen von 72 ms** und wiederholt
// ihn, solange gesendet wird.
//
// Das ist nicht Sparsamkeit, sondern wie Meteorscatter geht: man
// weiß nicht, wann ein Meteor kommt. Die Gegenstation hört nur die
// Bruchteile einer Sekunde, in denen die Spur da ist — und in denen
// muss ein ganzer Rahmen liegen. Darum geht derselbe Rahmen
// 208 Mal in eine 15-s-Periode.
//
// Gemessen (`tests/tst_msk144_sender.cpp`): **ein einzelner Rahmen
// von 72 ms reicht**, der eigene Dekoder liest ihn. Das ist die
// Grenze, auf der die ganze Betriebsart steht.
//
// ── Die Zahlen, aus `genmsk` gelesen ────────────────────────────────
//
// | | |
// | --- | --- |
// | Symbole je Rahmen | 144 |
// | Proben je Symbol | 6 (bei 12 kHz) |
// | Rahmen | **864** Proben = **72 ms** (= `NSPM` im Dekoder) |
// | Tonlagen | 1000 und 2000 Hz |
// | Vollaussteuerung | 8380000 von 8388607 (24 Bit) |
//
// Die zwei Tonlagen folgen aus der Rechnung: 12000/6 = 2000 Baud,
// MSK weicht um ein Viertel davon ab, also 1500 ± 500 Hz.
//
// ── Was diese Klasse NICHT tut ──────────────────────────────────────
//
// Sie tastet den Sender nicht. Wie bei `Ft8TxSource` ist das mit
// Absicht nicht ihre Sache: wer tastet, entscheidet auch über
// SWR-Grenze und Bandkante, und das gehört zu `BandPlanGuard`
// (`CLAUDE.local.md`: „Keine Ansicht, kein Regler und kein
// Vorwahlsatz umgeht ihn").
//
// =================================================================
// Modification history (Longpath):
//   2026-11-05 — Original for Longpath by Martin Fischer (OE5SOS),
//                 AI-assisted via Anthropic Claude (Claude Code).
// =================================================================

#pragma once

#include <QString>
#include <QVector>

#include <atomic>
#include <memory>

#include "core/TxMicRouter.h"

class Msk144Ldpc;

namespace Longpath {

/// Eine MSK144-Aussendung: ein Rahmen, immer wieder.
class Msk144TxSource : public TxMicRouter {
public:
    /// 12 kHz, wie der Dekoder.
    static constexpr int kAbtastrate = 12000;

    /// `NSPM` — 864 Proben, 72 ms.
    static constexpr int kRahmenProben = 864;

    /// Was `genmsk` als Vollaussteuerung schreibt
    /// (`msk144_encode.cpp`: `8380000.0*sin(pha)`). Die Grenze von
    /// 24 Bit ist 8388607.
    static constexpr double kVollaussteuerung = 8380000.0;

    explicit Msk144TxSource(int micRateHz = 48000);
    ~Msk144TxSource() override;

    /// Den Rahmen für `text` bauen. Die Nachrichtenschicht gehört
    /// dem Aufrufer und muss länger leben.
    ///
    /// Falsch heißt: nicht gesendet. Ein Rahmen aus Nullen wäre
    /// schlimmer — der brächte Leistung auf die Antenne und
    /// übertrüge nichts.
    bool vorbereiten(const QString& text, Msk144Ldpc* nachrichten);

    /// Anfangen. `dauerMs` ist, wie lange gesendet wird; 0 heißt
    /// eine ganze Periode (15 s).
    void starten(int dauerMs = 0);

    void abbrechen();

    bool laeuft() const { return m_laeuft.load(std::memory_order_relaxed); }

    /// Der Text, der gerade im Rahmen steht.
    QString text() const { return m_text; }

    /// Proben je Rahmen in der MIKROFONRATE — bei 48 kHz sind das
    /// 3456 (864 × 48000/12000). Für Anzeige und Prüfstand.
    ///
    /// Der Rahmen wird direkt in der Mikrofonrate erzeugt, ohne
    /// Umtaster: MSHVs `koef_srate` macht aus 6 Proben je Symbol 24.
    /// Warum nicht umtasten — siehe Msk144Tx.cpp.
    int rahmenProbenMic() const { return m_rahmen.size(); }

    // ── TxMicRouter ─────────────────────────────────────────────────

    int pullSamples(float* dst, int n) override;

private:
    const int m_micRateHz;

    /// EIN Rahmen, in der Mikrofonrate. Wird im Kreis gelesen.
    QVector<float> m_rahmen;
    QString m_text;

    std::atomic<bool> m_laeuft{false};
    /// Lage im Rahmen, läuft im Kreis.
    std::atomic<int> m_pos{0};
    /// Wie viele Proben noch zu senden sind. −1 heißt: bis jemand
    /// abbricht.
    std::atomic<int> m_restProben{0};
};

} // namespace Longpath
