// =================================================================
// src/gui/applets/Msk144Applet.h  (Longpath)
// =================================================================
//
// MSK144 — Meteorscatter. Das Fenster, in dem die Zeilen stehen.
//
// ── Was hier anders ist als beim FT8-Applet ─────────────────────────
//
// FT8 meldet alle 15 s einen Satz Zeilen; das Applet räumt die
// Tabelle auf und schreibt den neuen Satz hin. MSK144 meldet
// **mitten in der Periode**, sobald ein Burst da war — manchmal
// dreimal in zwei Sekunden, dann zwei Minuten nichts.
//
// Darum wird hier **nicht** je Periode geräumt: jede Zeile kommt
// unten dazu und bleibt stehen. Ein Burst, der um 20:14:03,4 kam,
// ist nicht weniger wert, weil um 20:14:15 die Periode zu Ende war.
//
// ── Gestaltung steht aus ────────────────────────────────────────────
//
// Dieses Applet ist nach dem Muster gebaut, das beim CW- und
// RTTY-Dekoder schon abgenommen ist: Statuszeile, Tabelle, eine
// Reihe Knöpfe. Die Spalten sind die, die WSJT-X für MSK144 zeigt.
//
// **Es hat keine eigene Gestaltungsrunde gehabt.** `CLAUDE.local.md`:
// „Technik Nereus, Design ich." Der Betreiber sieht Empfang und
// Senden zusammen und entscheidet dann über Form.
//
// =================================================================
// Modification history (Longpath):
//   2026-11-05 — Original for Longpath by Martin Fischer (OE5SOS),
//                 AI-assisted via Anthropic Claude (Claude Code).
// =================================================================

#pragma once

#include <QPointer>
#include <QWidget>

#include <memory>

#include "core/Msk144Stream.h"
#include "gui/applets/AppletWidget.h"

class QLabel;
class QPushButton;
class QTableWidget;
class QTimer;

// Diese zwei stehen im GLOBALEN Namensraum, nicht in `Longpath`:
// sie kommen aus `third_party/mshv_msk144/`, und fremder Quelltext
// bekommt keinen Longpath-Namensraum verpasst. Eine Vorausdeklaration
// INNERHALB von `Longpath` hat hier zuerst zwei neue, leere Typen
// erfunden -- der Uebersetzer meldete „incomplete type", und das war
// die Spur.
class Msk144Decoder;
class Msk144Ldpc;

namespace Longpath {

class AudioTapRing;
class Msk144Pack77;
class RadioModel;
class SliceModel;

class Msk144Applet : public AppletWidget {
    Q_OBJECT
public:
    explicit Msk144Applet(RadioModel* model, QWidget* parent = nullptr);
    ~Msk144Applet() override;

    QString appletId()    const override { return QStringLiteral("Msk144"); }
    QString appletTitle() const override { return QStringLiteral("MSK144"); }
    void    syncFromModel() override;

    /// Das Zahnrad rechts oben: Empfängerwahl und der Entzerrer.
    bool hasExtendedSettings() const override;
    void openExtendedSettings() override;

    /// Wie beim CW- und RTTY-Applet: von MainWindow bei jedem
    /// Wechsel des aktiven Empfängers neu gebunden.
    void setSlice(SliceModel* slice);

    // Für Prüfstände.
    ::Msk144Decoder* decoderForTest() const { return m_decoder.get(); }
    Msk144Stream*  streamForTest()  const { return m_strom; }
    QTableWidget*  tableForTest()   const { return m_tabelle; }
    QWidget*       stripForTest()   const;
    QLabel*        statusForTest()  const { return m_status; }
    QPushButton*   clearForTest()   const { return m_leerenBtn; }
    int            zeilenImFenster() const;

public slots:
    /// Den Entzerrer stellen und merken. 0 = aus, 1 = s, 2 = d,
    /// 3 = beide — die Stufen von `Msk144Decoder::SetMsk144RxEqual`.
    void setzeEntzerrer(int stufe);

private slots:
    void onZeile(const Longpath::Msk144Decode& zeile,
                 const QDateTime& periodenBeginn);
    void onPeriodeVorbei(const QDateTime& periodenBeginn, int funde);

private:
    void buildUI();
    void updateAudioTap();

    /// Die Zeile suchen, die dieselbe Meldung schon trägt. −1, wenn
    /// es sie nicht gibt.
    ///
    /// Gebraucht, weil der Dekoder **jede** Zeile zweimal meldet:
    /// einmal, sobald er sie gelesen hat, und noch einmal mit Dauer
    /// und MS-Rapport, wenn der Burst vorbei ist
    /// (`msk144_decode.cpp:2650`). Ohne das stünde jeder Burst
    /// doppelt im Fenster.
    int zeileSuchen(const Longpath::Msk144Decode& zeile) const;

    QPointer<SliceModel> m_slice;

    /// Der Dekoder, die Nachrichtenschicht und der Takt. Der
    /// Dekoder hält 25,2 MB auf dem Haufen — darum ein Zeiger und
    /// nicht ein Mitglied (siehe msk144_decoder.h).
    std::unique_ptr<::Msk144Decoder> m_decoder;
    std::unique_ptr<::Msk144Ldpc>    m_ldpc;
    std::unique_ptr<Msk144Pack77>  m_pack;
    Msk144Stream*                  m_strom{nullptr};

    std::unique_ptr<AudioTapRing> m_tapRing;
    QTimer* m_pumpTimer{nullptr};

    /// Verschachtelt deklariert, NICHT als `class BurstStreifen*`
    /// am Mitglied: das hätte eine Klasse im Namensraum `Longpath`
    /// erfunden, und `Msk144Applet::BurstStreifen` in der .cpp wäre
    /// eine andere gewesen. Derselbe Fehler wie bei der
    /// Vorausdeklaration von `Msk144Decoder` — der Übersetzer sagt
    /// beide Male „incomplete type".
    class BurstStreifen;

    QLabel*        m_status{nullptr};
    BurstStreifen* m_streifen{nullptr};
    QTableWidget*  m_tabelle{nullptr};
    QPushButton*   m_leerenBtn{nullptr};

    int m_periodenOhneFund{0};
    int m_entzerrer{0};
};

} // namespace Longpath
