#pragma once

// =================================================================
// src/gui/applets/RxApplet.h  (Longpath)
// =================================================================
//
// Ported from Thetis sources:
//   Project Files/Source/Console/console.cs, original licence from Thetis source is included below
//   Project Files/Source/Console/console.resx (upstream has no top-of-file header — project-level LICENSE applies)
//   Project Files/Source/Console/setup.cs, original licence from Thetis source is included below
//
// =================================================================
// Modification history (Longpath):
//   2026-04-17 — Reimplemented in C++20/Qt6 for NereusSDR by J.J. Boyd
//                 (KG4VCF), with AI-assisted transformation via Anthropic
//                 Claude Code.
//                 Structural pattern follows AetherSDR (ten9876/AetherSDR,
//                 GPLv3).
// =================================================================

//=================================================================
// console.cs
//=================================================================
// Thetis is a C# implementation of a Software Defined Radio.
// Copyright (C) 2004-2009  FlexRadio Systems 
// Copyright (C) 2010-2020  Doug Wigley
// Credit is given to Sizenko Alexander of Style-7 (http://www.styleseven.com/) for the Digital-7 font.
//
// This program is free software; you can redistribute it and/or
// modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program; if not, write to the Free Software
// Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.
//
// You may contact us via email at: sales@flex-radio.com.
// Paper mail may be sent to: 
//    FlexRadio Systems
//    8900 Marybank Dr.
//    Austin, TX 78750
//    USA
//
//=================================================================
// Modifications to support the Behringer Midi controllers
// by Chris Codella, W2PA, May 2017.  Indicated by //-W2PA comment lines. 
// Modifications for using the new database import function.  W2PA, 29 May 2017
// Support QSK, possible with Protocol-2 firmware v1.7 (Orion-MkI and Orion-MkII), and later.  W2PA, 5 April 2019 
// Modfied heavily - Copyright (C) 2019-2026 Richard Samphire (MW0LGE)
//
//============================================================================================//
// Dual-Licensing Statement (Applies Only to Author's Contributions, Richard Samphire MW0LGE) //
// ------------------------------------------------------------------------------------------ //
// For any code originally written by Richard Samphire MW0LGE, or for any modifications       //
// made by him, the copyright holder for those portions (Richard Samphire) reserves the       //
// right to use, license, and distribute such code under different terms, including           //
// closed-source and proprietary licences, in addition to the GNU General Public License      //
// granted above. Nothing in this statement restricts any rights granted to recipients under  //
// the GNU GPL. Code contributed by others (not Richard Samphire) remains licensed under      //
// its original terms and is not affected by this dual-licensing statement in any way.        //
// Richard Samphire can be reached by email at :  mw0lge@grange-lane.co.uk                    //
//============================================================================================//

// Migrated to VS2026 - 18/12/25 MW0LGE v2.10.3.12

//
// Upstream source 'Project Files/Source/Console/console.resx' has no top-of-file GPL header —
// project-level Thetis LICENSE applies.

//=================================================================
// setup.cs
//=================================================================
// Thetis is a C# implementation of a Software Defined Radio.
// Copyright (C) 2004-2009  FlexRadio Systems
// Copyright (C) 2010-2020  Doug Wigley
//
// This program is free software; you can redistribute it and/or
// modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program; if not, write to the Free Software
// Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.
//
// You may contact us via email at: sales@flex-radio.com.
// Paper mail may be sent to: 
//    FlexRadio Systems
//    8900 Marybank Dr.
//    Austin, TX 78750
//    USA
//
//=================================================================
// Continual modifications Copyright (C) 2019-2026 Richard Samphire (MW0LGE)
//=================================================================
//
//============================================================================================//
// Dual-Licensing Statement (Applies Only to Author's Contributions, Richard Samphire MW0LGE) //
// ------------------------------------------------------------------------------------------ //
// For any code originally written by Richard Samphire MW0LGE, or for any modifications       //
// made by him, the copyright holder for those portions (Richard Samphire) reserves the       //
// right to use, license, and distribute such code under different terms, including           //
// closed-source and proprietary licences, in addition to the GNU General Public License      //
// granted above. Nothing in this statement restricts any rights granted to recipients under  //
// the GNU GPL. Code contributed by others (not Richard Samphire) remains licensed under      //
// its original terms and is not affected by this dual-licensing statement in any way.        //
// Richard Samphire can be reached by email at :  mw0lge@grange-lane.co.uk                    //
//============================================================================================//

#pragma once

#include "AppletWidget.h"
#include "core/BoardCapabilities.h"
#include "core/FlexAutoRauschsperre.h"
#include "core/SkuUiProfile.h"
#include "core/WdspTypes.h"
#include "gui/widgets/TriBtn.h"
#include "models/Band.h"

#include <QBoxLayout>
#include <QResizeEvent>
#include <QList>
#include <QPushButton>
#include <QStringList>
#include <QVector>

#include <functional>
#include <optional>
#include <utility>

class QButtonGroup;
class QCheckBox;
class QComboBox;
class QPaintEvent;
class QGridLayout;
class QHBoxLayout;
class QLabel;
class QSlider;
class QSpinBox;
class QStackedWidget;
class QToolButton;
class QWidget;

namespace Longpath {

enum class HPSDRModel : int;
class BandwidthFilterPane;
class PanadapterModel;
class SliceModel;

// RxApplet — per-slice RX controls applet.
//
// Controls (17 total):
//  1.  Slice badge (A/B/C/D)
//  2.  Lock button (checkable, NYI)
//  3.  RX antenna button (Tier 1 wired)
//  4.  TX antenna button (Tier 1 wired)
//  5.  Filter width label
//  6.  Mode combo (Tier 1 wired)
//  7.  Filter preset buttons × 10 (Tier 1 wired)
//  8.  FilterPassband widget (ported from AetherSDR, Tier 1 wired)
//  9.  AGC combo (Tier 1 wired)
//  10. AGC threshold slider (NYI — setAgcThreshold not in SliceModel yet)
//  11. AF gain slider (removed §B4 — TitleBar + VfoWidget cover it)
//  12. Mute button (removed §B4 bench review — VfoWidget + TitleBar are the 2 surfaces)
//  13. Audio pan slider (NYI)
//  14. Squelch toggle + slider (NYI)
//  15. RIT toggle + offset + zero (NYI)
//  16. XIT toggle + offset + zero (NYI)
//  17. Step size + up/down (NYI)
class RxApplet : public AppletWidget {
    Q_OBJECT
public:
    explicit RxApplet(SliceModel* slice, RadioModel* model,
                      QWidget* parent = nullptr);

    QString appletId()    const override { return QStringLiteral("Rx"); }
    QString appletTitle() const override { return QStringLiteral("RX"); }
    void    syncFromModel() override;

    // Attach to a different slice (or nullptr to detach).
    void setSlice(SliceModel* slice);

    // The gear in the title bar opens the receive-profile sheet
    // (RxProfilePopup): AGC / NR / NB / ANF / squelch of this slice
    // under a name, loaded again with one click.
    bool hasExtendedSettings() const override { return true; }
    void openExtendedSettings() override;

    // Set the slice letter badge (0=A, 1=B, 2=C, 3=D)
    void setSliceIndex(int idx);

    // Phase 3F (Bug 3): rebuild the per-slice tab row to match the live slice
    // list and check the active slice. Hidden when <= 1 slice (the static
    // badge suffices). Clicking a tab emits sliceActivationRequested.
    // Workflow ported from AetherSDR RxApplet::updateSliceButtons
    // (RxApplet.cpp:1434 [@6a142807]); the Multi-Flex foreign-slot model is
    // dropped (Longpath owns the radio directly, no shared-client slots).
    void updateSliceButtons(const QVector<SliceModel*>& slices,
                            int activeSliceIndex);

    // --- Auto AGC-T visual update (Task 7 — matches VfoWidget) ---
    void updateAgcAutoVisuals(bool autoOn, float noiseFloorDbm, double offset);

    // Set the antenna list shown in the RX/TX antenna menus.
    void setAntennaList(const QStringList& ants);

    // ── Auto-SQL (2026-11-08) ────────────────────────────────────────
    //
    // Nur an der Flex: der SQL-Knopf hat dann drei Stellungen,
    // Aus -> SQL -> AUTO (AetherSDR RxApplet.cpp:962-1002 [@d58e2b8a]),
    // und in AUTO stellt der Regler den Abstand in dB ueber dem
    // gemessenen Rauschen (FlexAutoRauschsperre.h). Ob AUTO angeboten
    // wird, entscheidet der Aufrufer -- die Flex-Kenntnis gehoert nicht
    // in dieses Applet (wie bei anfQuickRequested).
    void setAutoSqlVerfuegbar(std::function<bool()> verfuegbar);
    void setAutoSqlMarge(int db);
    void setAutoSqlStand(double rauschDbm, int stufe);

public slots:
    // Phase 3P-I-a T16 — gate ANT buttons on caps.hasAlex + antenna count.
    // Hidden on HL2/Atlas and any board without an Alex front-end.
    void setBoardCapabilities(const Longpath::BoardCapabilities& caps);

    // Per-SKU UI overlay for antenna popup (B3) — mirrors VfoWidget::setHpsdrSku.
    // Called by MainWindow on currentRadioChanged after setBoardCapabilities.
    void setHpsdrSku(Longpath::HPSDRModel sku);

#ifdef LONGPATH_BUILD_TESTS
public:
    // Test-only: returns current step-att spinbox maximum (for range assertions).
    // Phase 3P-A Task 15.
    int stepAttMaxForTest() const;

    // Test-only: returns the number of visible ADC OVL badges.
    // Phase 3P-B Task 10: 1 for single-ADC boards, 2 for dual-ADC boards.
    int visibleOvlBadgeCountForTest() const;

    // Test-only: returns the item count in the preamp combo at construction.
    // Phase 3P-C Step 3: verifies per-board populate from BoardCapabilities.
    int preampComboItemCountForTest() const;
    /// Die Beschriftungen der Preamp-Liste, von oben nach unten.
    QStringList preampComboLabelsForTest() const;

    // Test-only: returns antenna number (1/2/3) shown by each button.
    // Phase 3P-F Task 4: verifies per-band wiring to AlexController.
    int activeRxAntennaForTest() const;
    int activeTxAntennaForTest() const;

    // Test-only: current text of the ATT/S-ATT/A-ATT label.
    // Issue #174: verifies the mi0bot-Thetis console.cs:21342-21365
    // [v2.10.3.13-beta2] HL2 A-ATT label flip on auto-att toggle.
    QString attLabelTextForTest() const;
private:
#endif

public:
    // SQL-Regler in FM: Thetis' 0-100-Skala <-> FM-Rauschsperre in dB
    // (2026-09-27, siehe RxApplet.cpp).
    static double fmSquelchDbFromSlider(int n);
    static int fmSquelchSliderFromDb(double dB);

private:
    // SQL-Knopf und -Regler aus dem Modell: in FM die FM-Rauschsperre,
    // sonst die Sprach-Sperre.
    void syncSquelchFromModel();
    // Beschriftung, Bereich und Wert des Reglers nach der Stellung.
    void applySqlModeVisuals();
    bool autoSqlAngeboten() const;
    bool autoSqlAktiv() const;
    std::function<bool()> m_autoSqlVerfuegbar;
    int    m_autoSqlMarge{FlexAutoRauschsperre::kMargeVorgabeDb};
    double m_autoSqlRauschDbm{0.0};
    int    m_autoSqlStufe{-1};

signals:
    void autoAgcToggled(bool on);
    // In AUTO: der Abstand ueber dem Rauschen wurde verstellt.
    void autoSqlMargeGeaendert(int db);
    void openSetupRequested();
    // Phase 3F (Bug 3): a slice tab was clicked; MainWindow routes this to
    // RadioModel::setActiveSlice. Mirrors AetherSDR
    // RxApplet::sliceActivationRequested (RxApplet.h:96 [@6a142807]).
    void sliceActivationRequested(int sliceIndex);

    // ── Vom Erbe der Flagge (2026-08-18) ─────────────────────────────
    //
    // Der Schnellregler-Rechtsklick. MainWindow leitet ihn auf dieselbe
    // Setup-Seite wie bisher — die Signale heissen darum wie die der
    // Flagge, damit die Verdrahtung dort eine Zeile bleibt.
    void openNrSetupRequested(Longpath::NrSlot slot);
    void openNbSetupRequested();
    /// Rechtsklick auf ANF. Der Empfaenger entscheidet, was er zeigt:
    /// am Flex den Schnellregler fuer die Staerke der Maschine, sonst
    /// die Einrichtungsseite. Die Flex-Kenntnis gehoert zum Aufrufer,
    /// nicht in dieses Applet.
    void anfQuickRequested(const QPoint& globalPos);
    /// Rechtsklick auf RXL: die Einrichtungsseite mit dem Abschnitt
    /// RX Leveler (Setup → DSP → AGC/ALC).
    void openRxLevelerSetupRequested();

protected:
    void resizeEvent(QResizeEvent* e) override;

private:
    void buildUi();
    void connectSlice(SliceModel* s);
    void applyColumnDirection();

    /// Unterhalb dieser Breite stehen die zwei Spalten untereinander.
    static constexpr int kStackColumnsBelowPx = 420;
    QBoxLayout* m_columns{nullptr};
    void disconnectSlice(SliceModel* s);
    void updateFilterLabel();

    // Phase 3P-F Task 4: read AlexController per-band assignments and push
    // them into SliceModel so the antenna buttons reflect the active band.
    void populateAntennaButtons(Longpath::Band band);

    static QString formatFilterWidth(int low, int high);

    // ── Model ──────────────────────────────────────────────────────────────
    SliceModel*      m_slice = nullptr;
    PanadapterModel* m_pan   = nullptr;  // observed for bandChanged (Phase 3P-F Task 4)
    QStringList m_antList{QStringLiteral("ANT1"), QStringLiteral("ANT2"), QStringLiteral("ANT3")};

    // Stored board capabilities and SKU profile for antenna popup construction
    // (AntennaPopupBuilder B3). Populated by setBoardCapabilities() + setHpsdrSku().
    // Optional so we can detect "not yet set" (null = no radio connected).
    std::optional<BoardCapabilities> m_popupCaps;
    std::optional<SkuUiProfile>      m_popupSku;

    // Filter presets for the active mode — (low_hz, high_hz) pairs from SliceModel::presetsForMode().
    // Rebuilt on every dspModeChanged via rebuildFilterButtons(mode).

    // ── Phase 3F (Bug 3): per-slice tab row (above Row 1) ─────────────────
    // One checkable QToolButton per live slice (A/B/C...). Hidden when the
    // slice count is <= 1. Exclusive group; the active slice is checked.
    QWidget*               m_sliceTabRow   = nullptr;
    QHBoxLayout*           m_sliceTabLayout= nullptr;
    QButtonGroup*          m_sliceGroup    = nullptr;
    QVector<QToolButton*>  m_sliceBtns;

    // ── Row 1: badge | lock | rx ant | tx ant | filter label ──────────────
    QLabel*      m_sliceBadge     = nullptr;   // Control 1
    QPushButton* m_lockBtn        = nullptr;   // Control 2
    QPushButton* m_rxAntBtn       = nullptr;   // Control 3
    QPushButton* m_txAntBtn       = nullptr;   // Control 4
    QLabel*      m_filterWidthLbl = nullptr;   // Control 5

    // ── Mode combo ────────────────────────────────────────────────────────
    QComboBox*   m_modeCombo      = nullptr;   // Control 6

    // ── Left column ───────────────────────────────────────────────────────
    // Control 17: Step size row
    TriBtn*      m_stepDown       = nullptr;
    QLabel*      m_stepLabel      = nullptr;
    TriBtn*      m_stepUp         = nullptr;

    // Control 7: Filter preset grid (10 buttons, 3×4 layout)
    QWidget*     m_filterContainer = nullptr;

    // Control 8: die Durchlassflaeche — seit 2026-08-20 dieselbe
    // Umsetzung wie in der grossen Kachel (BandwidthFilterPane).
    BandwidthFilterPane* m_filterPassband = nullptr;

    // ── Right column ──────────────────────────────────────────────────────

    // ── Erbe der VFO-Flagge (2026-08-18) ─────────────────────────────
    //
    // Die Flagge faellt ersatzlos weg (Zielbild Punkt 1). Fuenf Gruppen
    // lebten NUR dort und ziehen hierher; die Zaehlung davor steht im
    // Sitzungsprotokoll und ergab: Filtervorwahlen, Panorama und
    // Squelch NICHT (die stehen hier schon), diese fuenf schon.
    //
    // Lautstaerke und Stumm sind der siebte Verwaiste, den die erste
    // Zaehlung uebersehen hatte. In RxApplet.cpp stand dazu:
    //   „AF gain slider removed: TitleBar master volume + VfoWidget
    //    per-slice AF control are the canonical 2 surfaces."
    // Diese Kopfleiste mit Hauptlautstaerke GIBT ES IN Longpath NICHT
    // — ein aus AetherSDR mitgewanderter Satz. Ohne die Flagge haette
    // das Programm keine Lautstaerke und keine Stummschaltung gehabt.
    QSlider*     m_afSlider    = nullptr;
    QLabel*      m_afLabel     = nullptr;
    QPushButton* m_muteBtn     = nullptr;
    QPushButton* m_binBtn      = nullptr;

    // Die sieben Rauschminderungen. Gegenseitig ausschliessend ueber
    // SliceModel::setActiveNr — genau EINE laeuft, oder keine.

    // NB (dreistufig: Aus / NB / NB2), SNB, ANF, APF samt Abstimmung.
    QPushButton* m_nbBtn       = nullptr;
    QPushButton* m_snbBtn      = nullptr;
    QPushButton* m_anfBtn      = nullptr;
    QPushButton* m_apfBtn      = nullptr;
    QSlider*     m_apfSlider   = nullptr;
    QLabel*      m_apfLabel    = nullptr;

    // Receive leveler (RXL, aus NereusSDR @9f67ed048): an/aus und was er
    // gerade tut. Links an/aus: aus, oder die zuletzt gewaehlte Art (Auto,
    // bis die Einrichtung auf Custom stand) -- wie die Flagge upstream.
    QPushButton* m_rxlBtn      = nullptr;
    QLabel*      m_rxlGain     = nullptr;
    Longpath::RxLevelerMode m_rxlLatched{Longpath::RxLevelerMode::Auto};
    void refreshRxlReadout();

    /// Alle NR-Knoepfe in Reihenfolge, fuer das Nachfuehren aus dem
    /// Modell. Eine Liste statt sieben Zeilen: sieben Zeilen laufen
    /// auseinander, sobald eine achte dazukommt.

    void buildInheritedRows(class QVBoxLayout* col);

    /// Die drei modusabhaengigen Gruppen, aus der VFO-Flagge uebernommen
    /// (75cc2c35). Sichtbarkeitsregel in applyModeVisibility(); sie
    /// binden ihre Scheibe selbst und werden in setSlice() nachgezogen.
    class FmOptContainer*         m_fmContainer{nullptr};
    class DigOffsetContainer*     m_digContainer{nullptr};
    class RttyMarkShiftContainer* m_rttyContainer{nullptr};
    void applyModeVisibility(DSPMode mode);
    void wireInheritedRows();
    void syncInheritedFromSlice();

    // Control 13: Audio pan
    QSlider*     m_panSlider   = nullptr;

    // Control 14: Squelch
    QPushButton* m_sqlBtn      = nullptr;
    QSlider*     m_sqlSlider   = nullptr;

    // ATT/S-ATT row (between Squelch and AGC)
    QLabel*         m_attLabel{nullptr};
    QStackedWidget* m_attStack{nullptr};
    QComboBox*      m_preampCombo{nullptr};   // Page 0: ATT mode
    QSpinBox*       m_stepAttSpin{nullptr};   // Page 1: S-ATT mode

    // Controls 9 + 10: AGC
    QComboBox*   m_agcCombo    = nullptr;   // Control 9
    QSlider*     m_agcTSlider  = nullptr;   // Control 10
    QWidget*     m_agcTContainer{nullptr};
    QLabel*      m_agcTLabelWidget{nullptr};
    QLabel*      m_agcTLabel{nullptr};       // dB value readout
    QPushButton* m_agcAutoLabel{nullptr};  // clickable AUTO toggle
    QLabel*      m_agcInfoLabel{nullptr};
    bool         m_autoAgcActive{false};
    float        m_noiseFloorDbm{-200.0f};

    // Control 15: RIT
    QPushButton* m_ritOnBtn    = nullptr;
    QLabel*      m_ritLabel    = nullptr;
    QPushButton* m_ritZero     = nullptr;
    TriBtn*      m_ritMinus    = nullptr;
    TriBtn*      m_ritPlus     = nullptr;

    // Control 16: XIT
    QPushButton* m_xitOnBtn    = nullptr;
    QLabel*      m_xitLabel    = nullptr;
    QPushButton* m_xitZero     = nullptr;
    TriBtn*      m_xitMinus    = nullptr;
    TriBtn*      m_xitPlus     = nullptr;

    // Phase 3P-B Task 10: per-ADC ADC OVL badges.
    // Index 0 = ADC0 ("OVL" on single-ADC boards, "OVL₀" on dual-ADC).
    // Index 1 = ADC1 ("OVL₁" on dual-ADC boards only; nullptr on single-ADC).
    // Gate: BoardCapabilities::p2PreampPerAdc — true for OrionMKII family.
    // (p2PreampPerAdc is the proxy for "dual-ADC board" added in Task 6.)
    QLabel*      m_ovlBadges[3]{nullptr, nullptr, nullptr};
    QHBoxLayout* m_ovlRow{nullptr};

    // Phase 3P-B Task 10: RX1 preamp toggle for dual-ADC boards only.
    // Visible only when BoardCapabilities::p2PreampPerAdc=true.
    QCheckBox*   m_rx1PreampToggle{nullptr};
};

} // namespace Longpath
