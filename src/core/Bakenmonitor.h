#pragma once

// =================================================================
// src/core/Bakenmonitor.h  (Longpath)
// =================================================================
//
// Longpath-original.
//
// Der Ablauf des NCDXF/IARU-Bakenmonitors: nach UTC abstimmen, den Ton
// mitschreiben, nach jedem 10-s-Slot messen. Wer den Empfaenger stellt
// (welche Scheibe, welches Geraet), steht hinter BakenEmpfang; was
// gemessen wird, in Bakenmessung.
//
// ── Die Bandfolge ───────────────────────────────────────────────────
//
// Reihum bleibt der Monitor drei Minuten auf einem Band -- so hat man in
// dieser Zeit alle 18 Baken auf diesem Band gehoert, und es wird nicht
// alle zehn Sekunden umgeschaltet. Nach 15 Minuten ist alles einmal
// durch. Alternativ steht er fest auf einem Band.
//
// ── Was nicht gemessen wird ─────────────────────────────────────────
//
// Ein Slot, in dem gesendet wurde, mitten hinein gestartet oder
// umgestimmt wurde oder der Ton fehlte, bekommt „keine Messung" --
// nicht „nichts gehoert". Waehrend gesendet wird, stimmt der Monitor
// nicht um.
//
// Die Uhr ist austauschbar; der Pruefstand laesst die Zeit springen.
//
// Eine Messung rechnet rund 50 ms -- in einem eigenen Faden, damit der
// Wasserfall nicht alle zehn Sekunden stockt.
//
// =================================================================
// Modification history (Longpath):
//   2026-12-08 — Original fuer Longpath von Martin Fischer (OE5SOS),
//                 KI-gestuetzt ueber Anthropic Claude.
//   2026-12-08 — Protokollzeilen je Schlitz, Start, Stopp, Bandwechsel.
//                 Martin Fischer (OE5SOS), KI-gestuetzt ueber Anthropic
//                 Claude.
// =================================================================

#include "core/Bakenmessung.h"
#include "core/Bakenplan.h"

#include <QObject>
#include <QString>
#include <QVector>

#include <array>
#include <functional>
#include <optional>
#include <vector>

class QThread;
class QTimer;

namespace Longpath {

/// Der Empfaenger, den der Monitor benutzt. Nur Empfang: hier gibt es
/// absichtlich nichts, womit gesendet werden koennte.
class BakenEmpfang {
public:
    virtual ~BakenEmpfang() = default;

    /// Den Empfaenger belegen und sich den Zustand von vorher merken.
    /// false mit Grund, wenn es gerade nicht geht.
    virtual bool beginne(QString* warum) = 0;
    /// So abstimmen, dass ein Traeger auf `traegerHz` im Ton bei tonHz()
    /// erscheint.
    virtual void stimme(double traegerHz) = 0;
    virtual double tonHz() const = 0;
    /// Neuen Ton abholen: Mono, 48 kHz. Gibt die Anzahl zurueck.
    virtual int liesTon(float* mono, int hoechstens) = 0;
    virtual bool sendet() const = 0;
    /// Nicht leer, sobald der Empfaenger verloren ging (getrennt, von
    /// anderem belegt): dann beendet sich der Monitor mit diesem Grund.
    virtual QString abbruchGrund() const { return {}; }
    /// Wie der Empfaenger im Protokoll heisst.
    virtual QString name() const { return QStringLiteral("Empfaenger"); }
    /// Alles wieder so stellen, wie es vorher war.
    virtual void beende() = 0;
};

class Bakenmonitor : public QObject {
    Q_OBJECT

public:
    /// setBandWahl: reihum durch alle fuenf Baender.
    static constexpr int kReihum = -1;
    /// Soviel Ton nach Slotbeginn wird ausgewertet (die Aussendung samt
    /// Laufzeit des Tonwegs).
    static constexpr int kAuswertungMs = 11200;
    /// Takt, in dem der Monitor sich selbst weckt.
    static constexpr int kTaktMs = 50;
    /// So viele Messungen bleiben im Verlauf (90 Minuten).
    static constexpr int kVerlaufMax = 540;

    enum class OhneGrund {
        Keiner,
        Angefangen,    ///< mitten im Slot gestartet oder umgestellt
        Gesendet,
        KeinTon
    };

    struct Messung {
        qint64 slotBeginnMs{0};
        int    band{0};
        int    bake{0};
        Bakenmessung::Ergebnis ergebnis;
        OhneGrund grund{OhneGrund::Keiner};
    };

    explicit Bakenmonitor(QObject* parent = nullptr);
    ~Bakenmonitor() override;

    void setUhr(std::function<qint64()> utcMs);
    /// Nicht besitzend. Nur umstellen, solange der Monitor steht.
    void setEmpfang(BakenEmpfang* empfang);

    /// Im Betrieb rechnet die Messung in einem eigenen Faden; der
    /// Pruefstand kann sie sofort rechnen lassen.
    void setImHintergrund(bool an) { m_imHintergrund = an; }

    void setBandWahl(int band);
    int bandWahl() const { return m_bandWahl; }

    bool starte(QString* warum = nullptr);
    void stoppe();
    bool laeuft() const { return m_laeuft; }

    /// Ein Takt: Ton abholen, Slotgrenzen, Auswertung. Ruft im Betrieb
    /// der eigene Taktgeber, im Pruefstand der Pruefstand.
    void tick();

    /// Band, auf dem gerade gehoert wird (0..4), -1 solange er steht.
    int band() const { return m_laeuft ? m_band : -1; }
    /// Die Bake, die jetzt auf diesem Band sendet; -1 solange er steht.
    int bakeJetzt() const;
    /// Die letzte Messung dieser Bake auf diesem Band, wenn es eine gibt.
    const Messung* letzte(int bake, int band) const;
    const QVector<Messung>& verlauf() const { return m_verlauf; }
    /// Alle gemerkten Ergebnisse vergessen.
    void vergiss();

signals:
    void zustandGeaendert();
    void abgestimmt(int band);
    void gemessen(int bake, int band);
    /// Der Monitor hat sich selbst beendet.
    void abgebrochen(const QString& grund);

private:
    struct Slot {
        qint64 beginnMs{0};
        int    band{0};
        OhneGrund grund{OhneGrund::Keiner};
    };

    qint64 jetzt() const;
    int gewuenschtesBand(qint64 utcMs) const;
    void stimmeAuf(int band);
    void holeTon(qint64 utcMs);
    void werteAus(const Slot& slot);
    void uebernimm(Messung m);
    /// Eine INF-Zeile zu einem fertigen Schlitz.
    void protokolliere(const Messung& m) const;
    /// „20m 14.098500 MHz" plus Bandwahl, fuer Start und Bandwechsel.
    QString bandText() const;

    bool m_imHintergrund{true};
    std::vector<QThread*> m_rechner;
    std::function<qint64()> m_uhr;
    BakenEmpfang* m_empfang{nullptr};
    QTimer* m_takt{nullptr};
    bool m_laeuft{false};
    int m_bandWahl{kReihum};
    int m_band{0};
    qint64 m_startZyklusMs{0};

    Slot m_slot;                    ///< der laufende
    std::vector<Slot> m_wartend;    ///< fertig, wartet auf den Rest Ton

    std::vector<float> m_ton;       ///< die letzten Sekunden, 48 kHz mono
    qint64 m_tonEndeMs{0};          ///< Uhrzeit der letzten Probe

    std::array<std::array<std::optional<Messung>, Bakenplan::kBaender>,
               Bakenplan::kBaken> m_letzte{};
    QVector<Messung> m_verlauf;
};

} // namespace Longpath
