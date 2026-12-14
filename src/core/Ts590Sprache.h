// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// =================================================================
// src/core/Ts590Sprache.h  (Longpath)
// =================================================================
//
// no-port-check: Longpath-original.
//
// Der Sprachspeicher ueber den TS-590 (Betreiber, 2026-11-12: Punkt 2
// der Liste „was beim 590 noch heraus zu holen ist").
//
// ── Die Ausnahme von der Regel ─────────────────────────────────────
//
// Longpath tastet ein fremdes Geraet nicht -- das gilt weiter fuer MOX,
// die Sprechtaste und jeden anderen Weg. DIESE Klasse ist die eine,
// abgesicherte Ausnahme, und sie tastet nur, wenn ALLES stimmt:
//
//   1. Eingeschaltet in Setup → Companion rig (Vorgabe AUS).
//   2. Der 590 haengt per CAT an, Longpath ist mit ihm verbunden.
//   3. Ein Transverter ist eingestellt und nicht „nur Empfang" (IFo2).
//   4. Am Geraet steht DRV an: sonst ginge die Leistung auf die
//      Antennenbuchse statt auf den Transverter.
//   5. Die Leistung ist gelesen und hoechstens kMaxLeistungW.
//   6. Eine Sprachbetriebsart (USB, LSB, FM, AM).
//
// Faellt eine Bedingung WAEHREND der Sendung (DRV aus, Verbindung weg),
// geht der Sender sofort aus. Nach kMaxSendenMs geht er auf jeden Fall
// aus.
//
// ── Wie gesendet wird ──────────────────────────────────────────────
//
// `TX1;` ist beim 590 DATA SEND: gesendet wird der Ton der Datenleitung,
// die Menue 63 waehlt (USB). Das Mikrofon bleibt stumm. `RX;` beendet.
// Der Ton geht als 48 kHz Stereo an das USB-Tongeraet des 590; die
// Ansage holt diese Klasse selbst aus der WavTxSource des Spielers.
//
// ── Contesttauglich (2026-11-13) ───────────────────────────────────
//
// Zwischen dem 590 und der Ansage liegt keine Sprachbearbeitung von
// Longpath (an der ANAN laeuft dafuer die ganze WDSP-Kette). Darum hier:
//
//   * Vorlauf kVorlaufMs Stille nach TX1: der 590 und der Transverter
//     dahinter schalten erst um. Ohne ihn verschluckt der Sender die
//     erste Silbe -- und die Aufnahme beginnt seit heute direkt mit ihr.
//   * Hochpass und ein fester Pegel je Ansage (AnsageAufbereitung):
//     jede Ansage treibt die ALC gleich, egal wie laut sie aufgenommen
//     wurde. Die Verstaerkung wird bei jeder neu geladenen Ansage aus der
//     GANZEN Datei bestimmt, nicht im Lauf geregelt.
//
// ── VGS-1 (2026-11-30) ─────────────────────────────────────────────
//
// Steckt im 590 die VGS-1, kann er seine Ansagen selbst abspielen
// (Kanal 1/2 je 30 s, 3/4 je 15 s, aufgenommen am Geraet). Ist das
// eingestellt (CompanionRigVoiceKeyerVgs1, Vorgabe aus), startet F1…F4
// den Kanal mit `PB1;`…`PB4;` (TS-590S PC Command Reference, PB) statt
// TX1 und USB-Ton. Der 590 tastet dann selbst; es gelten dieselben
// Sperren wie oben. Ende: der Sender faellt ab (PTT ueber CAT). Kommt
// er nach kVgsAnlaufMs nicht, oder faellt eine Sperre, oder nach
// kMaxSendenMs: `PB0;` und `RX;`.
//
// =================================================================
// Modification history (Longpath):
//   2026-11-12 — Original fuer Longpath von Martin Fischer (OE5SOS),
//                 KI-gestuetzt ueber Anthropic Claude.
//   2026-11-13 — Vorlauf nach TX1, Hochpass und fester Pegel je
//                 Ansage; KI-gestuetzt ueber Anthropic Claude.
//   2026-11-30 — F1…F4 auf die VGS-1 des 590 (PB1…PB4);
//                 KI-gestuetzt ueber Anthropic Claude.
// =================================================================

#include "core/audio/AnsageAufbereitung.h"

#include <QObject>
#include <QPointer>
#include <QString>
#include <QTimer>
#include <QVector>

#include <memory>
#include <optional>

class QAudioSink;
class QIODevice;

namespace Longpath {

class CompanionRigController;
class WavTxSource;

class Ts590Sprache : public QObject
{
    Q_OBJECT

public:
    static constexpr int kMaxLeistungW = 5;
    static constexpr int kMaxSendenMs  = 30000;
    static constexpr int kPumpeMs      = 10;
    static constexpr int kRateHz       = 48000;
    // Stille nach TX1, bevor die Ansage beginnt. Der 590 schaltet in
    // einigen zehn ms um, der Transverter (PTT ueber REMOTE) dahinter
    // auch; 150 ms decken beides mit Reserve und fallen im Ruf nicht auf.
    static constexpr int kVorlaufMs    = 150;

    // VGS-1: vier Kanaele; so lange darf der 590 nach PBn brauchen, bis
    // er sendet, sonst wird abgebrochen.
    static constexpr int kVgsKanaele   = 4;
    static constexpr int kVgsAnlaufMs  = 3000;

    static QByteArray befehlSenden()   { return QByteArrayLiteral("W TX1; 0\n"); }
    static QByteArray befehlEmpfangen() { return QByteArrayLiteral("W RX; 0\n"); }
    /// PB1;…PB4; spielt den Kanal, PB0; haelt an.
    static QByteArray befehlVgs(int kanal)
    {
        return QByteArrayLiteral("W PB") + QByteArray::number(kanal) + QByteArrayLiteral("; 0\n");
    }
    /// Ist „F1…F4 aus der VGS-1" eingestellt?
    static bool vgsEingestellt();

    Ts590Sprache(CompanionRigController* rig, WavTxSource* quelle,
                 QObject* parent = nullptr);
    ~Ts590Sprache() override;

    /// Ist der Weg ueberhaupt gemeint? (Einstellung an, 590 per CAT.)
    /// Erst dann uebernimmt diese Klasse den Sprachspeicher.
    bool zustaendig() const;

    /// Leer: darf senden. Sonst ein Satz fuer den Betreiber.
    QString sperrgrund() const;

    /// Den Ton an den 590 legen. false, wenn das Tongeraet fehlt.
    bool legeWeg();
    void nimmWegZurueck();

    /// Tasten oder los. Leer bei Erfolg, sonst der Grund.
    QString taste(bool an);
    bool getastet() const { return m_getastet; }

    /// VGS-1: Kanal slot+1 abspielen. nullopt: nicht zustaendig (der
    /// Spieler nimmt seinen eigenen Weg). Sonst leer bei Erfolg oder der
    /// Grund, warum nicht.
    std::optional<QString> spieleVgs(int slot);
    /// Laufende VGS-1-Ansage anhalten (PB0, RX).
    void stoppeVgs();
    int vgsKanal() const { return m_vgsKanal; }
    void setVgsAnlaufMsForTest(int ms) { m_vgsAnlauf.setInterval(ms); }

    /// Fuer den Pruefstand: statt des USB-Tongeraets hier hinein schreiben.
    void setTonZielForTest(QIODevice* ziel) { m_testZiel = ziel; }
    void setMaxSendenMsForTest(int ms) { m_hoechstens.setInterval(ms); }
    float verstaerkungForTest() const { return m_verstaerkung; }
    void pumpeForTest() { pumpe(); }

signals:
    /// Der Sender ist durch diese Klasse an- oder ausgegangen.
    void getastetGeaendert(bool an);
    /// Ein Satz fuer den Betreiber (Sperre waehrend der Sendung, Frist).
    void hinweis(const QString& text);
    /// Die VGS-1-Ansage ist vorbei (abgespielt, angehalten oder abgebrochen).
    void vgsZuEnde();

private:
    void pumpe();
    void pruefeWaehrendDerSendung();
    void lasLos(const QString& grund);
    void beendeVgs(const QString& grund);
    void vgsSendet(bool an);

    CompanionRigController* m_rig;
    WavTxSource*            m_quelle;
    bool                    m_getastet{false};

    std::unique_ptr<QAudioSink> m_senke;
    QPointer<QIODevice>     m_ziel;
    QPointer<QIODevice>     m_testZiel;
    QTimer                  m_pumpe;
    QTimer                  m_hoechstens;
    QVector<float>          m_mono;
    QByteArray              m_stereo;

    int                     m_vorlaufRest{0};
    int                     m_geladen{-1};       // loadCount der Quelle
    float                   m_verstaerkung{1.0f};
    AnsageAufbereitung::Hochpass m_hochpass;

    int                     m_vgsKanal{0};       // 0 = keine VGS-Ansage
    bool                    m_vgsHatGesendet{false};
    QTimer                  m_vgsAnlauf;
};

} // namespace Longpath
