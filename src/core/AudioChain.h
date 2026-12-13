#pragma once
// no-port-check: Longpath-original. Liest nur vorhandene WDSP-Messer
// (TxChannel::get*Meter, die ihrerseits Thetis' GetTXAMeter-Aufrufe tragen).
// =================================================================
// src/core/AudioChain.h  (Longpath)
// =================================================================
// Audio Chain (2026-12-13, angeregt von NereusSDR 2026.12.1 Tools > Audio
// Chain): der Spitzenpegel nach jeder Sendestufe, in der Reihenfolge der
// WDSP-TXA-Kette (Mikrofon, EQ, Leveler, CFC, Compressor, ALC). Nur lesen:
// nichts wird verstellt, nichts gesendet. NereusSDRs eigene Messpunkte im
// Empfangsweg und die automatischen „TX Audio Guards" sind bewusst nicht
// uebernommen (WDSP-Umbau; Nachregeln des Sendetons hat der Betreiber
// am 2026-10-09 verworfen).
//
// Modification history (Longpath):
//   2026-12-13 — Original fuer Longpath von Martin Fischer (OE5SOS),
//                KI-gestuetzt ueber Anthropic Claude (Claude Code).
// =================================================================

#include <QString>
#include <QStringList>

#include <array>
#include <optional>

namespace Longpath {

class RadioModel;
class TxChannel;

struct AudioChainStand {
    static constexpr int kStufen = 6;
    // Wie es um die Messung steht: keine (kein eigener TX-Kanal, z. B. Flex),
    // nicht gesendet (Ruhe), oder gesendet mit Werten.
    // Check: TX Audio Check laeuft (Sendekette ohne Senden).
    enum class Lage { KeinKanal, Ruhe, Sendet, Check };
    Lage lage{Lage::KeinKanal};
    // dB je Stufe; std::nan = aus (WDSP meldet -400) oder unbekannt.
    std::array<double, kStufen> db{};
    std::array<bool, kStufen> aus{};

    static QStringList namen();
    // Aus einem Kanal (oder nullptr); `sendet` ob gerade gesendet wird.
    static AudioChainStand lies(const TxChannel* tx, bool sendet, bool check = false);
    static AudioChainStand lies(RadioModel* model);
    // Flex (2026-12-13): die Maschine misst selbst und meldet Mikrofon-Spitze
    // (MICPEAK, dBFS), Kompression (COMPPEAK, dB Absenkung, positiv) und ALC
    // (ALC, dBFS); EQ, Leveler und CFC kennt sie so nicht.
    // nullopt = nicht gemeldet.
    static AudioChainStand ausFlex(bool sendet, std::optional<double> mic,
                                   std::optional<double> comp, std::optional<double> alc);
    bool flex{false};
    // Text einer Zeile wie im Fenster: „-12.3 dBFS", „-0.4 dBFS  OVER",
    // „Bypassed", „Idle", „—".
    QString text(int stufe) const;
    // Ueber Vollaussteuerung (fuer die Farbe). An der Flex ist die
    // Compressor-Zeile eine Kompressionsstaerke, kein Pegel: nie „ueber“.
    bool ueber(int stufe) const;
};

} // namespace Longpath
