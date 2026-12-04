// =================================================================
// src/gui/applets/RxApplet.cpp  (Longpath)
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
//   2026-09-28 -- filter label shows the preset name when the running
//                 filter is a preset (Thetis console.cs:7721 [@852bf0e]),
//                 width otherwise; Martin Fischer (OE5SOS), AI-assisted via
//                 Anthropic Claude.
//   2026-12-04 -- Gruppe RX LEVELER: RXL an/aus und die Anzeige, wie weit er
//                 gerade hebt oder senkt. Bedienung und Texte aus dem
//                 Upstream NereusSDR @ 9f67ed048 (PR #786; RXL toggle by
//                 Brian Sutton (W4KZO), AI-assisted via xAI Grok; the RXL
//                 tag by J.J. Boyd (KG4VCF), AI-assisted via Anthropic Claude
//                 Code), in Longpath ins RX-Applet statt auf die Flagge, die
//                 es hier nicht gibt; Rechtsklick fuehrt zur Einrichtung.
//                 Martin Fischer (OE5SOS), KI-gestuetzt ueber Anthropic
//                 Claude.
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

#include "RxApplet.h"
#include "gui/ScopedChildWidget.h"
#include "gui/widgets/RxProfilePopup.h"
#include "core/RxProfileManager.h"
#include "core/dsp/RxLeveler.h"
#include "gui/styles/ThemeQss.h"

#include <QGuiApplication>

#include "core/LogCategories.h"
#include "core/BoardCapabilities.h"
#include "core/HpsdrModel.h"
#include "core/SkuUiProfile.h"
#include "core/P2RadioConnection.h"
#include "gui/AntennaPopupBuilder.h"
#include "gui/widgets/DspQuickPopups.h"
#include "core/RadioConnection.h"
#include "core/StepAttenuatorController.h"
#include "core/accessories/AlexController.h"
#include "gui/ComboStyle.h"
#include "gui/StyleConstants.h"
#include "gui/styles/PopupMenuStyle.h"
#include "gui/widgets/BandwidthFilterPane.h"
#include "gui/widgets/SliceColors.h"  // sliceColor — die eine Tabelle
#include "gui/widgets/VfoModeContainers.h"  // FM/DIG/RTTY — die drei
                                            // modusabhaengigen Gruppen
#include "models/PanadapterModel.h"
#include "models/FilterPresetStore.h"
#include "models/RadioModel.h"
#include "models/SliceModel.h"
#include "gui/widgets/FilterPresetEditDialog.h"

#include <algorithm>
#include <cmath>

#include <QAction>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QCursor>
#include <QPushButton>
#include <QSlider>
#include <QSpinBox>
#include <QStackedWidget>
#include <QToolButton>
#include <QVBoxLayout>

namespace Longpath {

// ─── RxApplet ─────────────────────────────────────────────────────────────────

RxApplet::RxApplet(SliceModel* slice, RadioModel* model, QWidget* parent)
    : AppletWidget(model, parent)
    , m_slice(slice)
{
    buildUi();

    // Phase 3P-F Task 4: observe the first panadapter for band changes so the
    // antenna buttons repopulate when the user QSYs across a band boundary.
    // Also do an initial populate at construction time.
    if (m_model && !m_model->panadapters().isEmpty()) {
        m_pan = m_model->panadapters().first();
        connect(m_pan, &PanadapterModel::bandChanged,
                this, &RxApplet::populateAntennaButtons);
        populateAntennaButtons(m_pan->band());
    }

    // Also repopulate when AlexController antennaChanged fires for the current band.
    if (m_model) {
        connect(&m_model->alexControllerMutable(), &AlexController::antennaChanged,
                this, [this](Band band) {
            if (m_pan && band == m_pan->band()) {
                populateAntennaButtons(band);
            }
        });
    }

    // Stage C2: subscribe to FilterPresetStore so user edits/reorders/resets
    // immediately update the filter button grid.
    if (m_model && m_model->filterPresetStore()) {
        connect(m_model->filterPresetStore(), &FilterPresetStore::presetsChanged,
                this, [this](DSPMode mode) {
            // Only rebuild when the changed mode matches the currently-active mode.
            // Seit 2026-09-28 haengt die Filterbeschriftung am Namen der
            // Vorgabe — ein umbenannter oder verschobener Platz muss sie
            // nachziehen.
            if (m_slice && mode == m_slice->dspMode()) {
                updateFilterLabel();
            }
        });
    }

    // ── Die Scheibe aus dem Konstruktor anschliessen ─────────────────
    //
    // Sie wurde bis 2026-08-18 nur ZUGEWIESEN (m_slice(slice) oben),
    // nie verbunden: connectSlice lief allein ueber setSlice(), und das
    // kehrt bei gleicher Scheibe frueh zurueck. Eine RxApplet, die ihre
    // Scheibe im Konstruktor bekommt, hat ihr also nie zugehoert — jede
    // Aenderung von aussen ging an der Anzeige vorbei.
    //
    // Gefunden vom Test zum Erbe der Flagge: NR1 an, dann NR2, und auf
    // dem Schirm leuchteten beide. Bis dahin fiel es nicht auf, weil in
    // MainWindow ohnehin setSlice() folgte; sobald die RxApplet aber
    // die einzige Flaeche fuer die Rauschminderung ist, ist es der
    // Unterschied zwischen „schaltet" und „schaltet und zeigt es".
    //
    // Doppelt verbunden wird dabei nichts: setSlice() kehrt bei
    // derselben Scheibe frueh zurueck, und bei einer anderen laeuft
    // disconnectSlice() zuerst.
    connectSlice(m_slice);

    syncFromModel();
}

void RxApplet::buildUi()
{
    // Outer layout: zero margins, zero spacing (title bar flush).
    // Inner body: 4px sides, 2px top/bottom, 2px row spacing.
    // From AetherSDR RxApplet::buildUI() outer/inner layout pattern.
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    auto* body = new QWidget(this);
    // Durchsichtig (Glas & Tiefe, 2026-09-17): die Platte malt das
    // Fenster bzw. die Zelle, siehe AppletFloatingWindow.
    body->setStyleSheet(QStringLiteral("background: transparent;"));
    auto* root = new QVBoxLayout(body);
    root->setContentsMargins(4, 2, 4, 2);
    root->setSpacing(2);
    outer->addWidget(body);

    // ── Phase 3F (Bug 3): per-slice tab row (populated by updateSliceButtons) ──
    // One checkable QToolButton per live slice (A/B/C...). Hidden until there
    // is more than one slice; then it lets the operator pick which slice the
    // RX applet (and active-slice surfaces) follow. Workflow ported from
    // AetherSDR RxApplet buildUI slice-tab row (RxApplet.cpp:347 [@6a142807]).
    {
        m_sliceTabRow = new QWidget(this);
        m_sliceTabRow->setVisible(false);  // shown once >1 slice exists
        m_sliceTabLayout = new QHBoxLayout(m_sliceTabRow);
        m_sliceTabLayout->setContentsMargins(0, 0, 0, 0);
        m_sliceTabLayout->setSpacing(2);
        m_sliceGroup = new QButtonGroup(this);
        m_sliceGroup->setExclusive(true);
        m_sliceTabLayout->addStretch();  // keep tabs left-aligned
        root->addWidget(m_sliceTabRow);

        connect(m_sliceGroup, &QButtonGroup::idClicked, this,
                [this](int sliceIndex) {
            if (sliceIndex >= 0) {
                emit sliceActivationRequested(sliceIndex);
            }
        });
    }

    // ── Row 1: badge | lock | RX ant | TX ant | stretch | filter label ────
    // From AetherSDR RxApplet.cpp lines 243-336
    {
        auto* row = new QHBoxLayout;
        row->setSpacing(3);

        // Control 1: Slice letter badge (A/B/C/D)
        // 20×20, bg #0070c0, white text, 3px radius
        m_sliceBadge = new QLabel(QStringLiteral("A"), this);
        m_sliceBadge->setFixedSize(20, 20);
        m_sliceBadge->setAlignment(Qt::AlignCenter);
        m_sliceBadge->setStyleSheet(QStringLiteral(
            "QLabel { background: %1; color: %2;"
            " border-radius: 6px; font-weight: bold; font-size: 11px; }"
        ).arg(Style::kBlueBg, Style::kBlueText));
        row->addWidget(m_sliceBadge);

        // Control 2: Lock button (checkable, 20×20, emoji 🔓/🔒)
        // Live in S2.9 — wired to SliceModel::setLocked (client-side guard).
        // Checked color: #4488ff.
        // §A2 one-off: #4488ff is Longpath-original "live blue" (lock + RX-ant accents).
        // Not the same as kBlueBg (#0070c0) or kAccent (#00b4d8). Flagged for B7/B3 review.
        m_lockBtn = new QPushButton(QString::fromUtf8("\xF0\x9F\x94\x93"), this); // 🔓
        m_lockBtn->setCheckable(true);
        m_lockBtn->setFixedSize(20, 20);
        m_lockBtn->setFlat(true);
        m_lockBtn->setStyleSheet(QStringLiteral(
            "QPushButton { font-size: 13px; padding: 0; background: transparent; border: none; }"
            "") + Style::aktivGelb());
        connect(m_lockBtn, &QPushButton::toggled, this, [this](bool locked) {
            m_lockBtn->setText(locked
                ? QString::fromUtf8("\xF0\x9F\x94\x92")   // 🔒
                : QString::fromUtf8("\xF0\x9F\x94\x93")); // 🔓
            if (!m_updatingFromModel && m_slice) {
                m_slice->setLocked(locked);
            }
        });
        row->addWidget(m_lockBtn);
        // Lock is live in S2.9 — no NYI badge.

        // Control 3: RX antenna button (flat, color #4488ff, transparent bg)
        // From AetherSDR RxApplet.cpp lines 270-289
        // §A2 one-off: #4488ff/"#66aaff" are Longpath-original "live blue" accent.
        // Not kAccent (#00b4d8). Flagged for B7/B3 review.
        m_rxAntBtn = new QPushButton(QStringLiteral("ANT1"), this);
        m_rxAntBtn->setObjectName(QStringLiteral("m_rxAntBtn"));
        m_rxAntBtn->setFlat(true);
        m_rxAntBtn->setStyleSheet(QStringLiteral(
            "QPushButton {"
            "  color: #4a7ba8; background: transparent; border: none;"  // §A2 one-off "live blue"
            "  font-size: 11px; font-weight: bold; padding: 0 2px;"
            "}"
            "QPushButton:hover { color: #4a7ba8; }"  // §A2 one-off hover derived from #4488ff
        ));
        connect(m_rxAntBtn, &QPushButton::clicked, this, [this] {
            // B3: AntennaPopupBuilder — capability-gated popup (Phase 3P-I-a T22).
            ScopedChildWidget<QMenu> menuOwner(window());   // stirbt nicht mit dem Rahmen, siehe ScopedChildWidget.h
            const QPointer<RxApplet> self(this);   // Menue am Fenster: ein nativer Vorfahr gab ihm keinen Fensterbezug (2026-09-30)
            QMenu& menu = *menuOwner.get();
            // Dark popup palette — without this, Ubuntu's default theme renders
            // items as dark-on-dark (only visible on hover). Issue #98.
            menu.setStyleSheet(Style::themed(QStringLiteral(
                "QMenu { background: #1a2a3a; color: #c8d8e8;"
                "        border: 1px solid #304050; }"
                "QMenu::item { padding: 4px 20px; }"
                "QMenu::item:selected { background: #2d5885; color: #ffffff; }")));
            const QString cur = m_slice ? m_slice->rxAntenna() : QString{};
            if (m_popupCaps && m_popupSku) {
                AntennaPopupBuilder::populate(&menu, *m_popupCaps, *m_popupSku,
                    AntennaPopupBuilder::Mode::RX, cur);
            } else {
                for (const QString& ant : m_antList) {
                    QAction* act = menu.addAction(ant);
                    act->setCheckable(true);
                    act->setChecked(ant == cur);
                }
            }
            menu.setStyleSheet(QString::fromLatin1(kPopupMenu));  // Phase 3P-I-a T22 — issue #98
            const QAction* sel = menu.exec(
                m_rxAntBtn->mapToGlobal(QPoint(0, m_rxAntBtn->height())));
            // Das Elternteil kann waehrend exec() gestorben sein — dann ist
            // auch das Menue weg und `this` eine Leiche. Siehe ScopedChildWidget.h.
            if (!menuOwner || !self) { return; }
            if (sel && m_slice) {
                const QString text = sel->data().isValid() ? sel->data().toString()
                                                           : sel->text();
                m_slice->setRxAntenna(text);
            }
        });
        row->addWidget(m_rxAntBtn);

        // Control 4: TX antenna button (flat, color #ff4444, transparent bg)
        // From AetherSDR RxApplet.cpp lines 292-311
        // §A2 one-off: #ff4444 used as semantic "TX color" (not error/danger indicator).
        // kRedBorder/kGaugeDanger are also #ff4444 but connote error — using them here
        // would misname the intent. #ff6666 is the hover. Flagged for B3 review.
        m_txAntBtn = new QPushButton(QStringLiteral("ANT1"), this);
        m_txAntBtn->setObjectName(QStringLiteral("m_txAntBtn"));
        m_txAntBtn->setFlat(true);
        m_txAntBtn->setStyleSheet(Style::themed(QStringLiteral(
            "QPushButton {"
            "  color: #c25a5c; background: transparent; border: none;"  // §A2 one-off TX color
            "  font-size: 11px; font-weight: bold; padding: 0 2px;"
            "}"
            "QPushButton:hover { color: #a86b6d; }"  // §A2 one-off hover derived from #ff4444
        )));
        connect(m_txAntBtn, &QPushButton::clicked, this, [this] {
            // B3: AntennaPopupBuilder TX mode — only main ANT1-3 (Phase 3P-I-a T22).
            ScopedChildWidget<QMenu> menuOwner(window());   // stirbt nicht mit dem Rahmen, siehe ScopedChildWidget.h
            const QPointer<RxApplet> self(this);   // Menue am Fenster: ein nativer Vorfahr gab ihm keinen Fensterbezug (2026-09-30)
            QMenu& menu = *menuOwner.get();
            // Dark popup palette — see RX button above. Issue #98.
            menu.setStyleSheet(Style::themed(QStringLiteral(
                "QMenu { background: #1a2a3a; color: #c8d8e8;"
                "        border: 1px solid #304050; }"
                "QMenu::item { padding: 4px 20px; }"
                "QMenu::item:selected { background: #2d5885; color: #ffffff; }")));
            const QString cur = m_slice ? m_slice->txAntenna() : QString{};
            if (m_popupCaps && m_popupSku) {
                AntennaPopupBuilder::populate(&menu, *m_popupCaps, *m_popupSku,
                    AntennaPopupBuilder::Mode::TX, cur);
            } else {
                for (const QString& ant : m_antList) {
                    QAction* act = menu.addAction(ant);
                    act->setCheckable(true);
                    act->setChecked(ant == cur);
                }
            }
            menu.setStyleSheet(QString::fromLatin1(kPopupMenu));  // Phase 3P-I-a T22 — issue #98
            const QAction* sel = menu.exec(
                m_txAntBtn->mapToGlobal(QPoint(0, m_txAntBtn->height())));
            // Das Elternteil kann waehrend exec() gestorben sein — dann ist
            // auch das Menue weg und `this` eine Leiche. Siehe ScopedChildWidget.h.
            if (!menuOwner || !self) { return; }
            if (sel && m_slice) {
                const QString text = sel->data().isValid() ? sel->data().toString()
                                                           : sel->text();
                m_slice->setTxAntenna(text);
            }
        });
        row->addWidget(m_txAntBtn);

        row->addStretch(1);

        // Control 5: Filter width label (color #00c8ff, 11px bold)
        // §A2 one-off: #00c8ff is a lighter cyan than kAccent (#00b4d8); distinct
        // intent (filter display highlight vs interactive accent). Not snapped.
        m_filterWidthLbl = new QLabel(QStringLiteral("2.9k"), this);
        m_filterWidthLbl->setAlignment(Qt::AlignCenter);
        m_filterWidthLbl->setStyleSheet(QStringLiteral(
            "QLabel { color: #4a7ba8; font-size: 11px; font-weight: bold; }"  // §A2 one-off filter highlight
        ));
        row->addWidget(m_filterWidthLbl);

        row->addStretch(1);

        root->addLayout(row);
    }

    // ── Control 6: Mode combo ─────────────────────────────────────────────
    // fixedHeight 20, applyComboStyle()
    // From AetherSDR RxApplet.cpp lines 359-381
    {
        m_modeCombo = new QComboBox(this);
        m_modeCombo->setFixedHeight(20);
        // Mode list mirrors the MainWindow Mode menu (MainWindow.cpp
        // 2960) -- the canonical Thetis 11 + Longpath-native RADE-U /
        // RADE-L from Phase 3R Task J1.  Both spellings use a hyphen
        // (SliceModel::modeName returns "RADE-U" / "RADE-L"), so combo
        // text must match for modeFromName round-trip to work.
        m_modeCombo->addItems({
            QStringLiteral("USB"), QStringLiteral("LSB"),
            QStringLiteral("CWU"), QStringLiteral("CWL"),
            QStringLiteral("AM"),  QStringLiteral("SAM"),
            QStringLiteral("FM"),  QStringLiteral("DSB"),
            QStringLiteral("DIGU"),QStringLiteral("DIGL"),
            QStringLiteral("DRM"),
            QStringLiteral("RADE-U"), QStringLiteral("RADE-L")
        });
        applyComboStyle(m_modeCombo);

        // Tier 1 wiring: mode combo → SliceModel::setDspMode()
        connect(m_modeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
                this, [this](int) {
            if (m_updatingFromModel || !m_slice) { return; }
            const QString name = m_modeCombo->currentText();
            m_slice->setDspMode(SliceModel::modeFromName(name));
        });
        root->addWidget(m_modeCombo);
    }

    // ── Two-column area ───────────────────────────────────────────────────
    // From AetherSDR RxApplet.cpp lines 443-878
    // left:right stretch = 2:3 (same as AetherSDR)
    // Die zwei Spalten liegen in einem QBoxLayout, dessen Richtung
    // resizeEvent() umschaltet: unter kStackColumnsBelowPx stehen sie
    // untereinander (2026-09-18). In der 268 px breiten Applet-Spalte
    // des Betreibers hatte die rechte Spalte 156 px, und MUTE/BIN,
    // NB/SNB/APF und der AGC-Regler lagen uebereinander — dieselbe
    // Falle wie beim Bandfilter, dieselbe Loesung (Umbruch statt
    // Quetschen).
    m_columns = new QBoxLayout(QBoxLayout::LeftToRight);
    m_columns->setSpacing(4);
    auto* columns = m_columns;

    // ── Left column ───────────────────────────────────────────────────────
    auto* leftCol = new QVBoxLayout;
    leftCol->setSpacing(2);

    // Control 17: Step size row — STEP: [<] [value] [>]
    // Cycles SliceModel::stepHz through kStageOneStepLadder
    // {1, 10, 100, 500, 1k, 10k}.
    {
        auto* row = new QHBoxLayout;
        row->setSpacing(0);

        auto* lbl = new QLabel(QStringLiteral("STEP:"), this);
        lbl->setFixedWidth(34);
        lbl->setStyleSheet(QStringLiteral(
            "QLabel { color: %1; font-size: 11px; }"
        ).arg(Style::kTextSecondary));
        row->addWidget(lbl);

        m_stepDown = new TriBtn(TriBtn::Left, this);
        row->addWidget(m_stepDown);

        m_stepLabel = new QLabel(QStringLiteral("100 Hz"), this);
        m_stepLabel->setAlignment(Qt::AlignCenter);
        m_stepLabel->setStyleSheet(Style::insetValueStyle());
        row->addWidget(m_stepLabel, 1);

        m_stepUp = new TriBtn(TriBtn::Right, this);
        row->addWidget(m_stepUp);

        leftCol->addLayout(row);

        // 2026-11-24: die Schrittweite steht jetzt in der Kopfleiste (Step,
        // zweizeilig). Die Zeile hier war doppelt und zog bei hoher Spalte
        // die Luft zwischen sich und die Filterfläche. Die Bauteile bleiben
        // (Modell-Abgleich, Prüfstände), sind aber verborgen.
        lbl->setVisible(false);
        m_stepDown->setVisible(false);
        m_stepLabel->setVisible(false);
        m_stepUp->setVisible(false);

        // Step arrows cycle through kStageOneStepLadder
        // {1, 10, 100, 500, 1k, 10k}. Down = previous, Up = next.
        // Wraps at both ends. Issue #69.
        connect(m_stepDown, &QPushButton::clicked, this, [this]() {
            if (!m_slice) { return; }
            const int current = m_slice->stepHz();
            int idx = 0;
            for (int i = 0; i < kStageOneStepLadderSize; ++i) {
                if (kStageOneStepLadder[i] == current) { idx = i; break; }
            }
            const int prev = (idx - 1 + kStageOneStepLadderSize)
                             % kStageOneStepLadderSize;
            m_slice->setStepHz(kStageOneStepLadder[prev]);
        });
        connect(m_stepUp, &QPushButton::clicked, this, [this]() {
            if (!m_slice) { return; }
            const int current = m_slice->stepHz();
            int idx = 0;
            for (int i = 0; i < kStageOneStepLadderSize; ++i) {
                if (kStageOneStepLadder[i] == current) { idx = i; break; }
            }
            const int next = (idx + 1) % kStageOneStepLadderSize;
            m_slice->setStepHz(kStageOneStepLadder[next]);
        });
    }

    // ── Die Filterwand ist ausgezogen (2026-08-21) ──────────────────
    //
    // Hier standen zehn Breiten in einem Raster. Sie stehen jetzt oben
    // in der Leiste: drei vorne, der Rest im „…", dazu eine eigene
    // Breite zum Eintippen. Auf Ansage: „bitte folgende sachen in die
    // leiste oben! bandbreite ... dies sollte nichts rechts in den
    // widgets stehen."
    //
    // Bearbeiten und Zuruecksetzen einzelner Presets sass auf dem
    // Rechtsklick dieser Knoepfe und ist NICHT verloren: derselbe
    // Dialog haengt an Setup -> DSP -> „Filter Presets"
    // (SetupDialog.cpp:613). Nachgesehen, bevor geschnitten wurde.

    // Control 8: FilterPassband — visual filter with drag-to-adjust
    // From AetherSDR RxApplet.cpp lines 504-513
    {
        // ── EINE Durchlassflaeche, nicht zwei ────────────────────
        //
        // Hier stand bis 2026-08-20 FilterPassbandWidget: ein FESTES
        // Trapez, dessen Form sich mit der Breite gar nicht aenderte,
        // und ohne Frequenzbezug. Daneben entstand am selben Tag
        // BandwidthFilterPane mit echter Achse.
        //
        // Zwei Flaechen, an denen man dasselbe zieht, sind eine zu
        // viel — das war beim Bauen schon vermerkt. Auf Ansage des
        // Betreibers steht jetzt hier dieselbe Flaeche wie in der
        // grossen Kachel, nur kleiner. Eine Umsetzung, zwei Plaetze.
        m_filterPassband = new BandwidthFilterPane(this);
        m_filterPassband->setSpan(10000);
        // 2026-05-12 bench fix (PR #238): pin a fixed height so the
        // passband visualization keeps its aspect when neighboring
        // rows shrink.  Earlier Expanding vertical policy let it
        // absorb the freed-up space when the filter-preset grid
        // shrank from 4 rows (10 SSB presets) to 1 row (RADE's
        // single 1.7K preset), stretching the passband widget to
        // ~4× its intended height.  Fixed vertical avoids that
        // re-flow whiplash.
        m_filterPassband->setFixedHeight(92);
        m_filterPassband->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        connect(m_filterPassband, &BandwidthFilterPane::filterChanged,
                this, [this](int lo, int hi) {
            if (m_slice) { m_slice->setFilterByHand(lo, hi); }
        });
        // Der mittlere Griff meldet die MITTE, damit das Modell beim
        // Anstossen die Breite erhalten kann — siehe
        // SliceModel::setFilterCenter.
        connect(m_filterPassband, &BandwidthFilterPane::filterCentreChanged,
                this, [this](int centre) {
            if (m_slice) { m_slice->setFilterCenter(centre); }
        });
        leftCol->addWidget(m_filterPassband);
        // Kein Platzhalter mehr unten: die Regler stehen direkt unter USB (Betreiber 2026-11-26).
        // 2026-11-24: „die Grafik vom Bandfilter benötigen wir dort nicht" —
        // die große Kachel BANDWIDTH FILTER zeigt dasselbe. Das Bauteil
        // bleibt (Modell-Abgleich, Prüfstände), ist aber verborgen und malt
        // nichts; die linke Spalte ist damit leer und bekommt keine Breite.
        m_filterPassband->setVisible(false);
    }

    columns->addLayout(leftCol, 0);   // leer (Filterbild verborgen): keine Breite

    // ── Right column ──────────────────────────────────────────────────────
    auto* rightCol = new QVBoxLayout;
    rightCol->setSpacing(2);

    // AGC-T container placed here after AGC combo is constructed below.
    // (§B4 ui-polish-cross-surface — bench feedback Plan 3 review)
    //
    // Die zwei Saetze darueber standen hier bis 2026-08-18 und lauteten
    // „Mute button removed: VfoWidget + TitleBar are the 2 canonical
    // surfaces" und „AF gain slider removed: TitleBar master volume +
    // VfoWidget per-slice AF control are the canonical 2 surfaces".
    // Beide nannten eine KOPFLEISTE MIT HAUPTLAUTSTAERKE, die es in
    // Longpath nie gegeben hat — ein aus AetherSDR mitgewanderter
    // Satz. Faktisch war die Flagge die einzige Flaeche; mit ihrem
    // Wegfall haette das Programm weder Lautstaerke noch Stumm gehabt.
    // Beide stehen jetzt hier, siehe buildInheritedRows().
    buildInheritedRows(rightCol);

    // Control 13: Audio pan slider — L ←→ R, center = 50
    // Wired to SliceModel::setAudioPan() — §B4 ui-polish-cross-surface.
    // Slider range 0–100, center 50 → mapped to SliceModel pan range −1.0..+1.0.
    {
        auto* row = new QHBoxLayout;
        row->setSpacing(4);

        auto* lLbl = new QLabel(QStringLiteral("L"), this);
        lLbl->setStyleSheet(QStringLiteral(
            "QLabel { color: %1; font-size: 11px; }"
        ).arg(Style::kTextSecondary));
        row->addWidget(lLbl);

        m_panSlider = new QSlider(Qt::Horizontal, this);
        m_panSlider->setRange(0, 100);
        m_panSlider->setValue(50);
        m_panSlider->setFixedHeight(18);
        m_panSlider->setStyleSheet(Style::sliderHStyle());
        connect(m_panSlider, &QSlider::valueChanged, this, [this](int val) {
            if (m_updatingFromModel || !m_slice) { return; }
            m_slice->setAudioPan((val - 50) / 50.0);
        });
        row->addWidget(m_panSlider, 1);

        auto* rLbl = new QLabel(QStringLiteral("R"), this);
        rLbl->setStyleSheet(QStringLiteral(
            "QLabel { color: %1; font-size: 11px; }"
        ).arg(Style::kTextSecondary));
        row->addWidget(rLbl);

        rightCol->addLayout(row);
    }

    // Control 14: Squelch toggle + slider
    // Wired to SliceModel::setSsqlEnabled() / setSsqlThresh() — §B4.
    // Slider 0–100 maps directly to ssqlThresh double (same units used by
    // SliceModel default of 16.0; VfoWidget uses the same 0–100 range).
    {
        auto* row = new QHBoxLayout;
        row->setSpacing(4);

        m_sqlBtn = greenToggle(QStringLiteral("SQL"), 52, 20);
        connect(m_sqlBtn, &QPushButton::toggled, this, [this](bool on) {
            // ── Warum das ins Protokoll geht (2026-10-31) ───────────
            //
            // Betreiber dreimal „squelch funktioniert nicht". Der Weg
            // hat zwei Haelften -- Knopf -> Modell und Modell ->
            // Maschine -- und ohne diese Zeile war von auszen nicht zu
            // sehen, welche der beiden schweigt. Die zweite meldet
            // sich schon („Flex: Rauschsperre ...").
            // Scheibe -1 heiszt: keine. Alles in einer Kette aus
            // `<<`, weil der Englisch-Pruefstand Zeilen, die mit
            // etwas anderem beginnen, als Beschriftung im Fenster
            // liest -- meine erste Fassung lief genau darauf auf.
            qCInfo(lcDsp).nospace()
                << "SQL-Knopf " << (on ? "an" : "aus")
                << " (Scheibe " << (m_slice ? m_slice->sliceIndex() : -1) << ")";
            if (m_updatingFromModel || !m_slice) { return; }
            // In FM die FM-Rauschsperre (2026-09-27) -- sonst war sie
            // nirgends zu erreichen. Thetis steuert je Betriebsart: im
            // FM-Zweig RXFMSquelchOn = true, SSqlOn/RXAMSquelchOn = false.
            if (m_slice->dspMode() == DSPMode::FM) {
                m_slice->setFmsqEnabled(on);
            } else if (autoSqlAngeboten()) {
                // ── Drei Stellungen an der Flex (2026-11-08) ──────────
                //
                // Aus -> SQL -> AUTO -> Aus, wie AetherSDRs cycleSqlMode
                // (RxApplet.cpp:963 [@d58e2b8a]). Der Knopf bleibt ein
                // Umschalter: SQL -> AUTO waere sonst ein „aus", darum
                // wird er dort wieder eingerastet.
                if (on) {
                    m_slice->setSsqlAuto(false);
                    m_slice->setSsqlEnabled(true);
                } else if (!m_slice->ssqlAuto()) {
                    {
                        QSignalBlocker bl(m_sqlBtn);
                        m_sqlBtn->setChecked(true);
                    }
                    qCInfo(lcDsp).nospace()
                        << "SQL-Knopf AUTO (Scheibe " << m_slice->sliceIndex() << ")";
                    m_slice->setSsqlAuto(true);
                } else {
                    m_slice->setSsqlEnabled(false);
                    m_slice->setSsqlAuto(false);
                }
            } else {
                m_slice->setSsqlEnabled(on);
            }
            applySqlModeVisuals();
        });
        row->addWidget(m_sqlBtn);

        m_sqlSlider = new QSlider(Qt::Horizontal, this);
        m_sqlSlider->setRange(0, 100);
        m_sqlSlider->setValue(20);
        m_sqlSlider->setFixedHeight(18);
        m_sqlSlider->setStyleSheet(Style::sliderHStyle());
        connect(m_sqlSlider, &QSlider::valueChanged, this, [this](int val) {
            qCInfo(lcDsp).nospace()
                << "SQL-Regler " << val
                << " (Scheibe " << (m_slice ? m_slice->sliceIndex() : -1) << ")";
            if (m_updatingFromModel || !m_slice) { return; }
            if (m_slice->dspMode() == DSPMode::FM) {
                m_slice->setFmsqThresh(fmSquelchDbFromSlider(val));
            } else if (autoSqlAktiv()) {
                // In AUTO der Abstand ueber dem Rauschen. Der Wert fuer
                // SQL von Hand (ssqlThresh) bleibt, wie er war.
                m_autoSqlMarge = val;
                emit autoSqlMargeGeaendert(val);
                applySqlModeVisuals();
            } else {
                m_slice->setSsqlThresh(static_cast<double>(val));
                applySqlModeVisuals();
            }
        });
        row->addWidget(m_sqlSlider, 1);

        rightCol->addLayout(row);
    }

    // NB controls intentionally absent from RxApplet per strict Thetis parity:
    // Thetis never puts NB controls on a per-slice applet. The valid Thetis
    // surfaces are (1) chkNB tri-state on the VFO flag, (2) Setup → DSP →
    // NB/SNB for tuning, (3) the DSP menu bar. An earlier draft shipped an
    // NB cycling button + Thr + Lag sliders here; removed 2026-04-22 to
    // match Thetis. Per-band NB MODE persistence still lives on SliceModel
    // (not tuning) so different bands can have different NB/NB2/Off states.

    // ATT/S-ATT row — between NB and AGC
    // From Thetis console.cs: comboPreamp / udRX1StepAttData (stacked)
    {
        auto* row = new QHBoxLayout;
        row->setSpacing(4);
        row->setContentsMargins(0, 0, 0, 0);

        m_attLabel = new QLabel(QStringLiteral("ATT"), this);
        m_attLabel->setFixedWidth(34);
        m_attLabel->setStyleSheet(QStringLiteral(
            "QLabel { color: %1; font-size: 11px; }").arg(Style::kTitleText));
        row->addWidget(m_attLabel);

        m_attStack = new QStackedWidget(this);
        m_attStack->setFixedHeight(20);

        // Page 0: Preamp combo (ATT mode — step att disabled).
        // Phase 3P-C Step 3: populate from BoardCapabilities::preampItemsForBoard()
        // at construction, not hardcoded. Matches Thetis SetComboPreampForHPSDR
        // console.cs:40755-40825 [@501e3f5] — per board at init time.
        m_preampCombo = new QComboBox(this);
        {
            const HPSDRHW initBoard = m_model
                ? m_model->hardwareProfile().effectiveBoard
                : HPSDRHW::Hermes;
            const bool initAlex = m_model
                ? m_model->boardCapabilities().hasAlexFilters
                : false;
            const auto initItems = BoardCapsTable::preampItemsForBoard(initBoard, initAlex);
            for (const auto& item : initItems) {
                m_preampCombo->addItem(QString::fromLatin1(item.label), item.modeInt);
            }
        }
        m_preampCombo->setFixedWidth(70);
        m_preampCombo->setFixedHeight(20);
        applyComboStyle(m_preampCombo);
        m_attStack->addWidget(m_preampCombo);

        // Page 1: Step att spinbox (S-ATT mode — step att enabled)
        // Phase 3P-A Task 15: initialize range from BoardCapabilities so HL2
        // (signed −28..+31 per mi0bot setup.cs:16085-16086 [v2.10.3.13-beta2])
        // is correct at widget creation, not only after connect.
        // From Thetis setup.cs:15765 [v2.10.3.13].
        {
            const bool capsPresent =
                m_model && m_model->boardCapabilities().attenuator.present;
            const int initMin = capsPresent
                ? m_model->boardCapabilities().attenuator.minDb : 0;
            const int initMax = capsPresent
                ? m_model->boardCapabilities().attenuator.maxDb : 31;
            m_stepAttSpin = new QSpinBox(this);
            m_stepAttSpin->setRange(initMin, initMax);
        }
        m_stepAttSpin->setSuffix(QStringLiteral(" dB"));
        m_stepAttSpin->setFixedWidth(70);
        m_stepAttSpin->setFixedHeight(20);
        m_attStack->addWidget(m_stepAttSpin);

        m_attStack->setCurrentIndex(0);  // default to preamp combo
        row->addWidget(m_attStack, 1);

        rightCol->addLayout(row);
    }

    // Controls 9 + 10: AGC combo + AGC threshold slider (Option B layout).
    // From AetherSDR RxApplet.cpp lines 738-768
    // Bench feedback after 39dbdd2: AGC-T slider was still cramped even with
    // its own row because auxiliary widgets (label 40 + value 32 + AUTO 30 =
    // ~102 px fixed) consumed most of the right-column width. Meanwhile the
    // AGC mode combo "Med" sat in its own row with empty space to the right.
    // Option B: combine AGC combo + AGC-T header into one header row; slider
    // gets its own full-container-width row immediately below.
    {
        m_agcTContainer = new QWidget(this);
        auto* containerLayout = new QVBoxLayout(m_agcTContainer);
        containerLayout->setContentsMargins(0, 0, 0, 0);
        containerLayout->setSpacing(2);

        // Header row: AGC mode combo | AGC-T label | stretch | dB value | AUTO
        auto* headerRow = new QHBoxLayout;
        headerRow->setSpacing(4);

        // Control 9: AGC combo (fixedWidth 52), items: Off/Long/Slow/Med/Fast
        // Tier 1 wired → SliceModel::setAgcMode()
        m_agcCombo = new QComboBox(m_agcTContainer);
        m_agcCombo->addItem(QStringLiteral("Off"),  static_cast<int>(AGCMode::Off));
        m_agcCombo->addItem(QStringLiteral("Long"), static_cast<int>(AGCMode::Long));
        m_agcCombo->addItem(QStringLiteral("Slow"), static_cast<int>(AGCMode::Slow));
        m_agcCombo->addItem(QStringLiteral("Med"),  static_cast<int>(AGCMode::Med));
        m_agcCombo->addItem(QStringLiteral("Fast"), static_cast<int>(AGCMode::Fast));
        m_agcCombo->setFixedWidth(64);   // 52 zeigte "Me" statt "Med" mit dem Glas-Auswahlfeld (Polsterung 8 + Pfeil 18)
        m_agcCombo->setFixedHeight(20);
        applyComboStyle(m_agcCombo);

        // Tier 1 wiring
        connect(m_agcCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
                this, [this](int idx) {
            if (m_updatingFromModel || !m_slice) { return; }
            const auto mode = static_cast<AGCMode>(
                m_agcCombo->itemData(idx).toInt());
            m_slice->setAgcMode(mode);
        });
        headerRow->addWidget(m_agcCombo);

        // Control 10 header: "AGC-T" label
        m_agcTLabelWidget = new QLabel(QStringLiteral("AGC-T"), m_agcTContainer);
        m_agcTLabelWidget->setStyleSheet(QStringLiteral("color: %1; font-size: 11px;").arg(Style::kLabelMid));
        m_agcTLabelWidget->setFixedWidth(40);
        headerRow->addWidget(m_agcTLabelWidget);

        headerRow->addStretch(1);

        m_agcTLabel = new QLabel(QStringLiteral("-20"), m_agcTContainer);
        m_agcTLabel->setStyleSheet(QStringLiteral("color: %1; font-size: 11px;").arg(Style::kTextPrimary));
        m_agcTLabel->setFixedWidth(32);
        m_agcTLabel->setAlignment(Qt::AlignRight);
        headerRow->addWidget(m_agcTLabel);

        // §A2 one-offs for AUTO badge (inactive state):
        // #18181a = near-black bg (darker than kDisabledBg #1a1a2a — no blue tint).
        // #445 / #556 = very dim purple-gray border/text (3-digit shorthands, off-palette).
        // #adff2f = lime-green hover accent (active-AUTO color, Longpath-original).
        // None of these map cleanly to a canonical constant; all kept as one-offs.
        m_agcAutoLabel = new QPushButton(QStringLiteral("AUTO"), m_agcTContainer);
        m_agcAutoLabel->setStyleSheet(
            QStringLiteral("QPushButton { background: #18181a; border: 1px solid #445;"  // §A2 one-off
                            "color: #556; font-size: 9px; padding: 0 3px; border-radius: 6px; }"
                            "QPushButton:hover { border-color: #c2924f; }"));
        m_agcAutoLabel->setFixedHeight(14);
        m_agcAutoLabel->setFixedWidth(30);
        m_agcAutoLabel->setCursor(Qt::PointingHandCursor);
        // From Thetis v2.10.3.13 setup.designer.cs:38679 — chkAutoAGCRX1.ToolTip
        m_agcAutoLabel->setToolTip(QStringLiteral("Automatically adjust AGC based on Noise Floor"));
        connect(m_agcAutoLabel, &QPushButton::clicked, this, [this]() {
            emit autoAgcToggled(!m_autoAgcActive);
        });
        headerRow->addWidget(m_agcAutoLabel);

        containerLayout->addLayout(headerRow);

        // Slider row: full container width — no sibling widgets.
        // From Thetis Project Files/Source/Console/console.cs:45977 — agc_thresh_point
        m_agcTSlider = new QSlider(Qt::Horizontal, m_agcTContainer);
        m_agcTSlider->setRange(-160, 0);
        m_agcTSlider->setValue(-20);
        m_agcTSlider->setFixedHeight(18);
        // Dieselbe Rinne wie jeder Regler im Haus (2026-09-18) — bis
        // dahin der letzte mit Qt-Kugel und flacher Rinne im RX-Feld.
        m_agcTSlider->setStyleSheet(Style::sliderHStyle());
        // From Thetis console.resx:8397 — ptbRF.ToolTip (ptbRF is the AGC-T slider)
        m_agcTSlider->setToolTip(QStringLiteral("AGC Max Gain - Operates similarly to traditional RF Gain. Right click AUTO based on noise floor."));
        containerLayout->addWidget(m_agcTSlider);

        // Second row: info sub-line (hidden by default)
        m_agcInfoLabel = new QLabel(m_agcTContainer);
        // §A2 one-off: #33aa33 is Longpath-original AGC-info green (one location).
        // Not in StyleConstants; distinct from kGreenBg/kGreenText. Kept as one-off.
        m_agcInfoLabel->setStyleSheet(QStringLiteral("color: #6fa384; font-size: 9px; padding: 0 2px;"));
        m_agcInfoLabel->hide();
        containerLayout->addWidget(m_agcInfoLabel);

        connect(m_agcTSlider, &QSlider::valueChanged, this, [this](int v) {
            m_agcTLabel->setText(QString::number(v));
            if (m_updatingFromModel || !m_slice) { return; }
            m_slice->setAgcThreshold(v);
        });

        // Right-click on AGC-T slider → directly open Setup dialog
        m_agcTSlider->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(m_agcTSlider, &QWidget::customContextMenuRequested,
                this, [this](const QPoint& /*pos*/) {
            emit openSetupRequested();
        });

        rightCol->addWidget(m_agcTContainer);
    }

    // 2026-11-24: die Dehnung stand HIER, vor RIT/XIT, und schob die beiden
    // im Combined ans untere Ende der Spalte, weit weg von den Reglern.
    // Sie steht jetzt hinter den Modus-Behältern (siehe unten).

    // Control 15: RIT toggle + offset + zero
    // Live-wired in S2.8 — SliceModel::setRitEnabled/setRitHz feed the
    // existing RxChannel::setShiftFrequency path via RadioModel.
    // From AetherSDR RxApplet.cpp lines 773-823
    {
        auto* row = new QHBoxLayout;
        row->setContentsMargins(0, 0, 0, 0);
        row->setSpacing(0);

        m_ritOnBtn = amberToggle(QStringLiteral("RIT"), -1, 20);
        m_ritOnBtn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        row->addWidget(m_ritOnBtn);

        row->addSpacing(2);

        m_ritZero = styledButton(QStringLiteral("0"), -1, 20);
        m_ritZero->setCheckable(false);
        row->addWidget(m_ritZero);

        row->addSpacing(2);

        m_ritMinus = new TriBtn(TriBtn::Left, this);
        row->addWidget(m_ritMinus);

        m_ritLabel = new QLabel(QStringLiteral("+0 Hz"), this);
        m_ritLabel->setAlignment(Qt::AlignCenter);
        m_ritLabel->setStyleSheet(Style::insetValueStyle());
        row->addWidget(m_ritLabel, 1);

        m_ritPlus = new TriBtn(TriBtn::Right, this);
        row->addWidget(m_ritPlus);

        // Wire RIT controls to SliceModel (live in S2.8).
        // Toggle → enable/disable RIT on the slice.
        connect(m_ritOnBtn, &QPushButton::toggled, this, [this](bool on) {
            if (m_updatingFromModel || !m_slice) { return; }
            m_slice->setRitEnabled(on);
        });
        // Minus/Plus → decrement/increment by current step, clamped to ±10000 Hz.
        connect(m_ritMinus, &QPushButton::clicked, this, [this]() {
            if (!m_slice) { return; }
            int step = m_slice->stepHz();
            m_slice->setRitHz(std::clamp(m_slice->ritHz() - step, -10000, 10000));
        });
        connect(m_ritPlus, &QPushButton::clicked, this, [this]() {
            if (!m_slice) { return; }
            int step = m_slice->stepHz();
            m_slice->setRitHz(std::clamp(m_slice->ritHz() + step, -10000, 10000));
        });
        // Zero → reset RIT offset to 0.
        connect(m_ritZero, &QPushButton::clicked, this, [this]() {
            if (!m_slice) { return; }
            m_slice->setRitHz(0);
        });

        rightCol->addLayout(row);

        // RIT controls are live — no NYI badge.
    }

    // Control 16: XIT toggle + offset + zero
    // Same structure as RIT. XIT stored for 3M-1 (TX phase); keep NYI badge.
    // From AetherSDR RxApplet.cpp lines 825-876
    {
        auto* row = new QHBoxLayout;
        row->setContentsMargins(0, 0, 0, 0);
        row->setSpacing(0);

        m_xitOnBtn = amberToggle(QStringLiteral("XIT"), -1, 20);
        m_xitOnBtn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        row->addWidget(m_xitOnBtn);

        row->addSpacing(2);

        m_xitZero = styledButton(QStringLiteral("0"), -1, 20);
        m_xitZero->setCheckable(false);
        row->addWidget(m_xitZero);

        row->addSpacing(2);

        m_xitMinus = new TriBtn(TriBtn::Left, this);
        row->addWidget(m_xitMinus);

        m_xitLabel = new QLabel(QStringLiteral("+0 Hz"), this);
        m_xitLabel->setAlignment(Qt::AlignCenter);
        m_xitLabel->setStyleSheet(Style::insetValueStyle());
        row->addWidget(m_xitLabel, 1);

        m_xitPlus = new TriBtn(TriBtn::Right, this);
        row->addWidget(m_xitPlus);

        rightCol->addLayout(row);

        // Wire XIT controls to SliceModel (B6).
        // Toggle → enable/disable XIT on the slice.
        connect(m_xitOnBtn, &QPushButton::toggled, this, [this](bool on) {
            if (m_updatingFromModel || !m_slice) { return; }
            m_slice->setXitEnabled(on);
        });
        // Minus/Plus → decrement/increment by current step, clamped to ±10000 Hz.
        connect(m_xitMinus, &QPushButton::clicked, this, [this]() {
            if (!m_slice) { return; }
            int step = m_slice->stepHz();
            m_slice->setXitHz(std::clamp(m_slice->xitHz() - step, -10000, 10000));
        });
        connect(m_xitPlus, &QPushButton::clicked, this, [this]() {
            if (!m_slice) { return; }
            int step = m_slice->stepHz();
            m_slice->setXitHz(std::clamp(m_slice->xitHz() + step, -10000, 10000));
        });
        // Zero → reset XIT offset to 0.
        connect(m_xitZero, &QPushButton::clicked, this, [this]() {
            if (!m_slice) { return; }
            m_slice->setXitHz(0);
        });
    }

    // ── Die drei modusabhaengigen Gruppen ─────────────────────────────────
    //
    // Sie hingen bis 2026-08-18 in der VFO-Flagge. Mit ihrem Ausbau war
    // VfoModeContainers.{h,cpp} zwar noch im Baum und baute auch, wurde
    // aber von KEINER Flaeche mehr konstruiert: FM-CTCSS, DIG-Versatz und
    // RTTY-Mark/Shift waren fuer den Bediener unerreichbar. Nur zwei
    // Tests erreichten den Code noch -- also genau der Fall, in dem eine
    // gruene Suite nichts ueber Benutzbarkeit sagt.
    //
    // Sie stehen am Ende der rechten Spalte, hinter RIT/XIT: die Flagge
    // hatte sie ebenso am Ende ihres DSP-Bereichs, und sie sind selten
    // sichtbar (je einer von acht Modi), gehoeren also nicht zwischen die
    // Regler, die immer da sind.
    m_fmContainer = new FmOptContainer(this);
    m_fmContainer->setVisible(false);
    rightCol->addWidget(m_fmContainer);

    m_digContainer = new DigOffsetContainer(this);
    m_digContainer->setVisible(false);
    rightCol->addWidget(m_digContainer);

    m_rttyContainer = new RttyMarkShiftContainer(this);
    m_rttyContainer->setVisible(false);
    rightCol->addWidget(m_rttyContainer);

    // Stand die Scheibe schon VOR buildUi() fest, bekommen die drei sie
    // hier -- der Konstruktor setzt m_slice direkt und ruft niemals
    // setSlice(), wo die Weitergabe sonst passiert. Die Flagge hatte
    // dieselbe Zeile aus demselben Grund (VfoWidget.cpp:1581 vor 75cc2c35);
    // ich hatte sie beim Umzug weggelassen, und
    // tst_rx_applet_inherited::modeContainersReadTheSlice hat es gemeldet:
    // die Behaelter standen da, zeigten aber ihre Vorgabewerte statt der
    // Scheibe.
    if (m_slice) {
        m_fmContainer->setSlice(m_slice);
        m_digContainer->setSlice(m_slice);
        m_rttyContainer->setSlice(m_slice);
        applyModeVisibility(m_slice->dspMode());
    }

    // Kein Platzhalter mehr unten: die Regler stehen direkt unter USB (Betreiber 2026-11-26).

    columns->addLayout(rightCol, 3);
    root->addLayout(columns);
    applyColumnDirection();

    // Phase 3P-B Task 10: ADC OVL badge row + RX1 preamp toggle.
    //
    // Number of badges depends on BoardCapabilities::adcCount.  We gate on
    // p2PreampPerAdc (added Task 6) as the "dual-ADC board" proxy — it's
    // true for OrionMKII family (ANAN-7000DLE / 8000DLE / AnvelinaPro3) and
    // false for Saturn (single-ADC at the wire layer) and all P1 boards.
    {
        const bool dualAdc = m_model
            && m_model->boardCapabilities().p2PreampPerAdc;
        const int  adcCount = dualAdc ? 2 : 1;

        // OVL badge row ────────────────────────────────────────────────────
        m_ovlRow = new QHBoxLayout;
        m_ovlRow->setSpacing(4);
        m_ovlRow->setContentsMargins(0, 2, 0, 0);

        static const char* kOvlStyleNormal =
            "QLabel { background: rgba(255,255,255,0.06);"
            " color: rgba(255,255,255,0.45);"
            " border: 1px solid rgba(255,255,255,0.12);"
            " border-radius: 6px; font-size: 9px; font-weight: bold;"
            " padding: 1px 4px; }";

        // 2026-04-21: OVL badges are retained as backing state for the
        // StepAttenuatorController signal target and for
        // tst_rxapplet_adc_ovl's visibleOvlBadgeCountForTest() (which
        // only checks badge existence, not layout visibility). They are
        // NOT added to the visible row — the authoritative ADC-overload
        // indicator now lives on the MainWindow status bar, left of
        // STATION, mirroring Thetis's ucInfoBar Warning() placement.
        for (int i = 0; i < adcCount; ++i) {
            QString label = (adcCount == 1)
                ? QStringLiteral("OVL")
                : QStringLiteral("OVL") + QString(i == 0 ? "\u2080" : "\u2081");
            m_ovlBadges[i] = new QLabel(label, this);
            m_ovlBadges[i]->setStyleSheet(QString::fromLatin1(kOvlStyleNormal));
            m_ovlBadges[i]->setAlignment(Qt::AlignCenter);
            m_ovlBadges[i]->hide();  // not added to m_ovlRow; hidden
        }

        m_ovlRow->addStretch(1);

        // RX1 preamp toggle (dual-ADC boards only) ────────────────────────
        if (dualAdc) {
            m_rx1PreampToggle = new QCheckBox(QStringLiteral("RX1 preamp"), this);
            m_rx1PreampToggle->setStyleSheet(QStringLiteral(
                "QCheckBox { color: %1; font-size: 11px; }"
                "QCheckBox::indicator { width: 12px; height: 12px; }").arg(Style::kTitleText));
            // Phase 3P-B Task 10: RX1 preamp wires to P2RadioConnection::setRx1Preamp
            // which routes to CodecContext.p2Rx1Preamp → byte 1403 bit 1.
            connect(m_rx1PreampToggle, &QCheckBox::toggled, this, [this](bool on) {
                if (!m_model) { return; }
                auto* conn = qobject_cast<class P2RadioConnection*>(m_model->connection());
                if (!conn) { return; }
                // P2RadioConnection lives on m_connThread.  Dispatch onto its
                // event loop so the m_rx[1].preamp mutation and the resulting
                // sendCmdHighPriority() run on the connection thread, not the
                // GUI thread.  (Codex PR #94 review.)
                QMetaObject::invokeMethod(conn, [conn, on] { conn->setRx1Preamp(on); },
                                          Qt::QueuedConnection);
            });
            m_ovlRow->addWidget(m_rx1PreampToggle);
        }

        root->addLayout(m_ovlRow);
    }

    // Der freie Platz gehoert ganz nach unten. Ohne diesen Platzhalter
    // verteilt Qt die Resthoehe auf die Zeilen: die Regler standen ueber
    // das ganze Feld verstreut (Betreiber 2026-11-30, „hatten wir bereits
    // anders gebaut"). Er sitzt hier und nicht in den Spalten -- in der
    // linken schob er untereinander die Regler von der Betriebsart weg
    // (der Anlass vom 2026-11-26).
    root->addStretch(1);

    // ── Tooltips ──────────────────────────────────────────────────────────
    // Longpath native — no Thetis per-slice badge equivalent
    m_sliceBadge->setToolTip(QStringLiteral("Slice identifier"));
    // From Thetis console.resx:5787 — chkVFOLock.ToolTip
    m_lockBtn->setToolTip(QStringLiteral("Keeps the VFO from changing while in the middle of a QSO."));
    // From Thetis console.resx:8277 — chkRxAnt.ToolTip
    m_rxAntBtn->setToolTip(QStringLiteral("Toggles receive antenna between RX and TX antennas for RX1"));
    // Longpath native — no single Thetis TX-antenna tooltip
    m_txAntBtn->setToolTip(QStringLiteral("Select the transmit antenna port"));
    // Longpath native — filter label: preset name (Thetis panelFilter title)
    // or passband width
    m_filterWidthLbl->setToolTip(QStringLiteral("Current filter: preset name, or passband width"));
    // Longpath native — Thetis uses discrete radio buttons per mode
    m_modeCombo->setToolTip(QStringLiteral("Select operating mode"));
    // m_muteBtn und m_afSlider sind 2026-08-18 zurueckgekommen — die
    // Kopfleiste mit Hauptlautstaerke, auf die die alten Kommentare
    // hier verwiesen, hat es in Longpath nie gegeben. Ihre Hinweise
    // stehen bei ihrem Aufbau in buildInheritedRows().
    wireInheritedRows();
    // From Thetis console.resx:4554 — comboAGC.ToolTip
    m_agcCombo->setToolTip(QStringLiteral("Automatic Gain Control Mode Setting"));
    // From Thetis console.resx:8397 — ptbRF.ToolTip (ptbRF is the AGC-T slider)
    m_agcTSlider->setToolTip(QStringLiteral("AGC Max Gain - Operates similarly to traditional RF Gain. Right click AUTO based on noise floor."));
    // From Thetis console.resx:4335 — chkRIT.ToolTip
    m_ritOnBtn->setToolTip(QStringLiteral("Receive Incremental Tuning - offset RX frequency by value below in Hz."));
    // From Thetis console.resx:4416 — chkXIT.ToolTip (TX gated by Phase 3M-1)
    m_xitOnBtn->setToolTip(QStringLiteral("Transmit Incremental Tuning - offset TX frequency by the value below in Hz."));
}

// Ist der laufende Filter eine Vorgabe, steht ihr NAME da, wie in Thetis:
//   panelFilter.Text = "Filter - " + rx1_filters[(int)_rx1_dsp_mode].GetName(f);
// From Thetis console.cs:7721 [@852bf0e] (RX2: console.cs:38256).
// Sonst die Breite. Thetis hat dafuer keinen Fall — ein von Hand gezogener
// Filter liegt dort auf VAR1 und heisst „Var 1"; wir fuehren keinen
// gewaehlten Platz und zeigen stattdessen die Breite.
//
// Der Unterschied ist sichtbar: CW F10 ist ±13 Hz, also 26 Hz breit, und
// heisst „25"; bis 2026-09-28 stand hier „26".
void RxApplet::updateFilterLabel()
{
    if (!m_slice) {
        m_filterWidthLbl->setText(QStringLiteral("---"));
        return;
    }
    const DSPMode mode = m_slice->dspMode();
    const int low  = m_slice->filterLow();
    const int high = m_slice->filterHigh();
    FilterPresetStore* store = m_model ? m_model->filterPresetStore() : nullptr;
    const QString name = store ? store->nameForEdges(mode, low, high)
                               : FilterPresetStore::defaultNameForEdges(mode, low, high);
    m_filterWidthLbl->setText(name.isEmpty() ? formatFilterWidth(low, high) : name);
}

// Kleines „k" wie in den Thetis-Namen („2.7k"), damit eine Vorgabe und
// eine von Hand gezogene Breite gleich geschrieben stehen (bis 2026-09-28
// „2.7K").
QString RxApplet::formatFilterWidth(int low, int high)
{
    const int width = qAbs(high - low);
    if (width >= 1000) {
        return QStringLiteral("%1k").arg(width / 1000.0, 0, 'g', 3);
    }
    return QStringLiteral("%1").arg(width);
}

void RxApplet::setSlice(SliceModel* slice)
{
    if (m_slice == slice) { return; }
    disconnectSlice(m_slice);
    m_slice = slice;
    connectSlice(m_slice);
    // Die drei Gruppen halten ihre eigene Scheibenbindung; sie muessen
    // sie beim Wechsel mitbekommen, sonst bedienen sie weiter die alte.
    if (m_fmContainer)   { m_fmContainer->setSlice(m_slice); }
    if (m_digContainer)  { m_digContainer->setSlice(m_slice); }
    if (m_rttyContainer) { m_rttyContainer->setSlice(m_slice); }
    syncFromModel();
    // Sichtbarkeit NACH syncFromModel: der Modus steht erst danach fest.
    applyModeVisibility(m_slice ? m_slice->dspMode() : DSPMode::LSB);
}

// ── Sichtbarkeit der drei modusabhaengigen Gruppen ────────────────────────
//
// Regel woertlich uebernommen aus VfoWidget::applyModeVisibility
// (src/gui/widgets/VfoWidget.cpp, geloescht in 75cc2c35). Sie ist nicht
// hergeleitet, sondern die Regel, die die Flagge hatte:
//
//   FM   -> mode == FM
//   DIG  -> DIGL oder DIGU        (Thetis fuehrt getrennte Versaetze je
//                                  Seitenband, der Behaelter routet selbst)
//   RTTY -> NUR DIGL              (RTTY ist eine DIGL-Untermenge; das ist
//                                  der Grund, warum RTTY und DIG zugleich
//                                  sichtbar sind und nicht abwechselnd)
void RxApplet::applyModeVisibility(DSPMode mode)
{
    if (m_fmContainer) {
        m_fmContainer->setVisible(mode == DSPMode::FM);
        if (mode == DSPMode::FM) { m_fmContainer->syncFromSlice(); }
    }
    if (m_digContainer) {
        const bool dig = (mode == DSPMode::DIGL || mode == DSPMode::DIGU);
        m_digContainer->setVisible(dig);
        if (dig) { m_digContainer->syncFromSlice(); }
    }
    if (m_rttyContainer) {
        m_rttyContainer->setVisible(mode == DSPMode::DIGL);
        if (mode == DSPMode::DIGL) { m_rttyContainer->syncFromSlice(); }
    }
}

void RxApplet::openExtendedSettings()
{
    if (!m_model || !m_model->rxProfileManager()) { return; }
    // A fresh sheet each time: Qt::Popup closes on a click beside it and
    // WA_DeleteOnClose takes it away; the profiles live in the manager.
    auto* popup = new RxProfilePopup(m_model->rxProfileManager(), m_slice, this);
    popup->setAttribute(Qt::WA_DeleteOnClose);
    popup->showBelow(this);
}

void RxApplet::setSliceIndex(int idx)
{
    static const char* kLetters[] = {"A", "B", "C", "D"};
    if (idx >= 0 && idx < 4) {
        m_sliceBadge->setText(QString::fromLatin1(kLetters[idx]));
    }
}

// Phase 3F (Bug 3): rebuild the per-slice tab row to mirror the live slice
// list. Workflow ported from AetherSDR RxApplet::updateSliceButtons
// (RxApplet.cpp:1434 [@6a142807]); Longpath drops the Multi-Flex
// foreign/empty slot model (we own the radio directly) and renders one tab
// per existing slice, the active one checked. The tab's button-group id is
// the slice's actual sliceIndex() (NOT the list position), because
// RadioModel::removeSlice does not reindex survivors — activation must target
// the slice the operator clicked.
void RxApplet::updateSliceButtons(const QVector<SliceModel*>& slices,
                                  int activeSliceIndex)
{
    if (!m_sliceTabRow || !m_sliceGroup || !m_sliceTabLayout) {
        return;
    }

    // <= 1 slice: the static letter badge in Row 1 is enough; hide the tabs.
    if (slices.size() <= 1) {
        m_sliceTabRow->setVisible(false);
        return;
    }

    // Rebuild the button set when the count changes. The set is tiny
    // (<= maxSlices), so a full rebuild on count change is cheap and keeps
    // the id<->slice mapping correct after a mid-list removal.
    if (m_sliceBtns.size() != slices.size()) {
        QSignalBlocker blocker(m_sliceGroup);
        while (!m_sliceBtns.isEmpty()) {
            QToolButton* btn = m_sliceBtns.takeLast();
            m_sliceGroup->removeButton(btn);
            delete btn;
        }
        // Insert tabs before the trailing stretch (index count() - 1) so they
        // stay left-aligned.
        for (int i = 0; i < slices.size(); ++i) {
            auto* btn = new QToolButton(m_sliceTabRow);
            btn->setCheckable(true);
            btn->setFixedSize(22, 20);
            m_sliceBtns.append(btn);
            const int insertAt = m_sliceTabLayout->count() - 1;
            m_sliceTabLayout->insertWidget(insertAt < 0 ? 0 : insertAt, btn);
        }
    }

    // Apply per-slice label / colour / id / checked state.
    QSignalBlocker blocker(m_sliceGroup);
    for (int i = 0; i < slices.size(); ++i) {
        SliceModel* s = slices.at(i);
        QToolButton* btn = m_sliceBtns.at(i);
        if (!s || !btn) { continue; }

        const int sliceIdx = s->sliceIndex();
        // sliceLetter() derives from the slice id. The guard that used to sit
        // here -- isNull() ? QChar('A' + sliceIdx) : sliceLetter() -- never took
        // its fallback, because the stored letter defaulted to 'A' and a
        // defaulted QChar is not null. That is why the slice buttons read
        // A, A, A instead of A, B, C.
        btn->setText(QString(s->sliceLetter()));
        // Re-key the button-group id to this slice's index on every refresh
        // (a mid-list removal can shift which slice sits at position i).
        m_sliceGroup->removeButton(btn);
        m_sliceGroup->addButton(btn, sliceIdx);

        const QColor c = sliceColor(sliceIdx);
        btn->setStyleSheet(Style::themed(QStringLiteral(
            "QToolButton { background: #2c2c31; color: %1; border: 1px solid %1;"
            " border-radius: 6px; font-weight: bold; font-size: 11px; padding: 0; }"
            "QToolButton:checked { background: %1; color: #0a0a14; }")
            .arg(c.name())));
        btn->setToolTip(QStringLiteral("Slice %1").arg(s->sliceLetter()));
        btn->setChecked(sliceIdx == activeSliceIndex);
    }

    m_sliceTabRow->setVisible(true);
}

void RxApplet::setAntennaList(const QStringList& ants)
{
    m_antList = ants;
    // Update button labels to show current selection if changed
    if (m_slice) {
        m_rxAntBtn->setText(m_slice->rxAntenna());
        m_txAntBtn->setText(m_slice->txAntenna());
    }
}

// Phase 3P-I-a T16 — hide antenna buttons on boards without Alex.
// HL2 / Atlas / bare-ADC SKUs have no antenna relay; the buttons
// would be zombie controls (visible but no-op) and would mislead users.
// Matches VfoWidget::setBoardCapabilities (T15) one-for-one so the whole
// header row stays in sync.
void RxApplet::setBoardCapabilities(const BoardCapabilities& caps)
{
    const bool showAnt = caps.hasAlex && caps.antennaInputCount >= 3;
    if (m_rxAntBtn) { m_rxAntBtn->setVisible(showAnt); }
    if (m_txAntBtn) { m_txAntBtn->setVisible(showAnt); }

    // hermes-filter-debug Bug 1: re-range the S-ATT spinbox from caps on
    // every board change.  The construction-time setRange (line 599) runs
    // before any radio is identified and may pick up the default 0..31 if
    // boardCapabilities() is uninitialised; the post-connect block in
    // connectSlice() only fires when the slice happens to be re-set after
    // the radio is up.  This hook is the canonical board-driven path: it
    // runs on every currentRadioChanged emission (MainWindow.cpp:1400-1403)
    // so HL2's signed -28..+31 range (mi0bot setup.cs:16085-16086
    // [v2.10.3.13-beta2]) takes effect as soon as caps are known.
    if (m_stepAttSpin && caps.attenuator.present) {
        m_stepAttSpin->setRange(caps.attenuator.minDb, caps.attenuator.maxDb);
    }

    // Die Preamp-Liste gehoert genauso zum Board. Gebaut wird das Applet
    // vor jeder Verbindung (Hermes-Vorgabe), und connectSlice() fuellt nur
    // nach, wenn die Scheibe NACH dem Verbinden gesetzt wird -- an der
    // SunSDR2 QRP blieb so die ANAN-Liste 0/-10/-20/-30 stehen statt
    // +10/0/-10/-20 (live 2026-09-25). Danach die Stufe waehlen, die der
    // Regler gerade hat; preampModeChanged zieht spaetere Aenderungen nach.
    if (m_preampCombo) {
        const auto items = BoardCapsTable::preampItemsForBoard(
            caps.board, caps.hasAlexFilters);
        int current = m_preampCombo->currentData().toInt();
        if (m_model && m_model->stepAttController()) {
            current = static_cast<int>(m_model->stepAttController()->preampMode());
        }
        QSignalBlocker blk(m_preampCombo);
        m_preampCombo->clear();
        for (const auto& item : items) {
            m_preampCombo->addItem(QString::fromLatin1(item.label), item.modeInt);
        }
        const int idx = m_preampCombo->findData(current);
        if (idx >= 0) { m_preampCombo->setCurrentIndex(idx); }
    }

    // B3: store caps for AntennaPopupBuilder (popup lambdas read this).
    m_popupCaps = caps;
}

// B3: per-SKU UI overlay for antenna popup — mirrors VfoWidget::setHpsdrSku.
// Called by MainWindow on currentRadioChanged after setBoardCapabilities.
void RxApplet::setHpsdrSku(HPSDRModel sku)
{
    m_popupSku = skuUiProfileFor(sku);
}

// ── Model → UI sync ───────────────────────────────────────────────────────────

void RxApplet::syncFromModel()
{
    if (!m_slice) { return; }

    m_updatingFromModel = true;

    // Das Erbe der Flagge zuerst — es haengt an nichts, was darunter
    // steht, und faellt so beim Lesen nicht zwischen die Zeilen.
    syncInheritedFromSlice();

    // Mode combo
    {
        const QString name = SliceModel::modeName(m_slice->dspMode());
        const int idx = m_modeCombo->findText(name);
        if (idx >= 0) { m_modeCombo->setCurrentIndex(idx); }
    }

    // AGC combo
    {
        const int modeVal = static_cast<int>(m_slice->agcMode());
        for (int i = 0; i < m_agcCombo->count(); ++i) {
            if (m_agcCombo->itemData(i).toInt() == modeVal) {
                m_agcCombo->setCurrentIndex(i);
                break;
            }
        }
    }

    // AF gain slider removed — see §B4.

    // Mute removed from RxApplet (§B4 bench review) — VfoWidget is the surface.
    // Pan / SQL — wired in §B4
    {
        QSignalBlocker bl(m_panSlider);
        // SliceModel pan: −1.0..+1.0 → slider 0..100 (center = 50)
        m_panSlider->setValue(qRound(m_slice->audioPan() * 50.0 + 50.0));
    }
    syncSquelchFromModel();

    // AGC-T slider initial pull (§B1 fix-up).
    if (m_agcTSlider) {
        QSignalBlocker bl(m_agcTSlider);
        const int t = m_slice->agcThreshold();
        m_agcTSlider->setValue(t);
        if (m_agcTLabel) {
            m_agcTLabel->setText(QString::number(t));
        }
    }

    // Antenna buttons
    m_rxAntBtn->setText(m_slice->rxAntenna());
    m_txAntBtn->setText(m_slice->txAntenna());

    // Filter label + preset buttons + passband widget
    updateFilterLabel();
    m_filterPassband->setFilter(m_slice->filterLow(), m_slice->filterHigh());
    m_filterPassband->setVfoFrequency(m_slice->frequency());
    m_filterPassband->setHasFrequency(m_slice->frequency() > 0.0);

    // Lock state (S2.9)
    m_lockBtn->setChecked(m_slice->locked());
    m_lockBtn->setText(m_slice->locked()
        ? QString::fromUtf8("\xF0\x9F\x94\x92")   // 🔒
        : QString::fromUtf8("\xF0\x9F\x94\x93")); // 🔓

    // RIT state (S2.8)
    m_ritOnBtn->setChecked(m_slice->ritEnabled());
    {
        const int hz = m_slice->ritHz();
        m_ritLabel->setText(QStringLiteral("%1%2 Hz")
            .arg(hz >= 0 ? QStringLiteral("+") : QString{})
            .arg(hz));
    }

    // XIT state (B6)
    {
        QSignalBlocker bl(m_xitOnBtn);
        m_xitOnBtn->setChecked(m_slice->xitEnabled());
    }
    {
        const int hz = m_slice->xitHz();
        m_xitLabel->setText(QStringLiteral("%1%2 Hz")
            .arg(hz >= 0 ? QStringLiteral("+") : QString{})
            .arg(hz));
    }

    // Step size label (Issue #69)
    m_stepLabel->setText(QStringLiteral("%1 Hz").arg(m_slice->stepHz()));

    // NB button + NB1 tuning sliders removed from RxApplet per strict Thetis
    // parity. NB state lives on VFO flag, Setup → DSP → NB/SNB, and menu bar.

    m_updatingFromModel = false;
}

void RxApplet::connectSlice(SliceModel* s)
{
    if (!s) { return; }

    // ── Das Erbe der Flagge folgt dem Modell ─────────────────────────
    //
    // Ohne diese Zeilen setzt ein Klick zwar das Modell, aber die
    // uebrigen Knoepfe bleiben stehen, wie sie standen. Bei der
    // Rauschminderung faellt das sofort auf: NR1 an, dann NR2 — das
    // Modell fuehrt NR2, auf dem Schirm leuchten beide. Die Auswahl ist
    // gegenseitig ausschliessend, also muss das Ausschliessen auch zu
    // sehen sein.
    //
    // Ein Sammelanschluss statt sieben einzelner: die Aenderung EINER
    // Groesse zieht ohnehin alle Knoepfe des Erbes nach, und sieben
    // Verbindungen, die dasselbe tun, laufen irgendwann auseinander.
    const auto refresh = [this]() {
        m_updatingFromModel = true;
        syncInheritedFromSlice();
        m_updatingFromModel = false;
    };
    connect(s, &SliceModel::activeNrChanged,        this, refresh);
    connect(s, &SliceModel::anfEnabledChanged,      this, refresh);
    connect(s, &SliceModel::nbModeChanged,          this, refresh);
    connect(s, &SliceModel::snbEnabledChanged,      this, refresh);
    connect(s, &SliceModel::apfEnabledChanged,      this, refresh);
    connect(s, &SliceModel::apfTuneHzChanged,       this, refresh);
    connect(s, &SliceModel::afGainChanged,          this, refresh);
    connect(s, &SliceModel::mutedChanged,           this, refresh);
    connect(s, &SliceModel::binauralEnabledChanged, this, refresh);
    connect(s, &SliceModel::rxLevelerModeChanged,   this, refresh);
    // Die laufende Verstaerkung kommt zehnmal je Sekunde: nur die Anzeige,
    // nicht das ganze Erbe.
    connect(s, &SliceModel::rxLevelerGainDbChanged, this,
            [this](double) { refreshRxlReadout(); });
    connect(s, &SliceModel::dspModeChanged, this,
            [this](Longpath::DSPMode) { refreshRxlReadout(); });

    // Mode change → update combo + filter grid + passband widget
    connect(s, &SliceModel::dspModeChanged, this, [this](DSPMode mode) {
        m_updatingFromModel = true;
        const QString name = SliceModel::modeName(mode);
        const int idx = m_modeCombo->findText(name);
        if (idx >= 0) { m_modeCombo->setCurrentIndex(idx); }
        m_updatingFromModel = false;
        // Rebuild filter buttons for the new mode (canonical preset list from SliceModel)
        updateFilterLabel();

        // Die drei modusabhaengigen Gruppen mitziehen -- ohne das bliebe
        // die Gruppe des VORIGEN Modus stehen.
        applyModeVisibility(mode);
    });

    // AGC change → update combo
    connect(s, &SliceModel::agcModeChanged, this, [this](AGCMode mode) {
        m_updatingFromModel = true;
        const int modeVal = static_cast<int>(mode);
        for (int i = 0; i < m_agcCombo->count(); ++i) {
            if (m_agcCombo->itemData(i).toInt() == modeVal) {
                m_agcCombo->setCurrentIndex(i);
                break;
            }
        }
        m_updatingFromModel = false;
    });

    // AF gain slider removed from RxApplet (§B4) — signal handled by VfoWidget.

    // mutedChanged removed from RxApplet (§B4 bench review) — VfoWidget is the surface.
    // Pan / SQL model → UI sync (§B4)
    connect(s, &SliceModel::audioPanChanged, this, [this](double pan) {
        QSignalBlocker bl(m_panSlider);
        m_panSlider->setValue(qRound(pan * 50.0 + 50.0));
    });
    // SQL zeigt in FM die FM-Rauschsperre, sonst die Sprach-Sperre.
    connect(s, &SliceModel::ssqlEnabledChanged, this, [this](bool) { syncSquelchFromModel(); });
    connect(s, &SliceModel::ssqlThreshChanged, this, [this](double) { syncSquelchFromModel(); });
    connect(s, &SliceModel::ssqlAutoChanged, this, [this](bool) { syncSquelchFromModel(); });
    connect(s, &SliceModel::fmsqEnabledChanged, this, [this](bool) { syncSquelchFromModel(); });
    connect(s, &SliceModel::fmsqThreshChanged, this, [this](double) { syncSquelchFromModel(); });
    connect(s, &SliceModel::dspModeChanged, this, [this](DSPMode) { syncSquelchFromModel(); });

    // AGC-T slider model→UI sync (§B1 fix-up).
    // The B1 alignment commits added AGC-T writing (m_slice->setAgcThreshold)
    // but omitted the reverse direction, leaving VfoWidget and RxApplet sliders
    // decoupled. Use QSignalBlocker to avoid the echo loop identical to the
    // muted/audioPan/ssqlThresh connects above.
    connect(s, &SliceModel::agcThresholdChanged, this, [this](int v) {
        if (m_agcTSlider) {
            QSignalBlocker bl(m_agcTSlider);
            m_agcTSlider->setValue(v);
            if (m_agcTLabel) {
                m_agcTLabel->setText(QString::number(v));
            }
        }
    });

    // Filter change → update label + buttons + passband widget
    connect(s, &SliceModel::filterChanged, this, [this](int lo, int hi) {
        updateFilterLabel();
        m_filterPassband->setFilter(lo, hi);
    });

    // Die Achse des Filterbilds folgt dem VFO. syncFromModel() setzt sie
    // nur beim Binden der Scheibe; danach stand sie fest — auf dem
    // Simulator-Bild vom 2026-09-21 zeigte das RX-Applet noch
    // 14.221…14.229, waehrend der Panadapter laengst auf 7.100 MHz war.
    // Dasselbe Loch wie am 2026-08-22 im Bandfilter-Applet, nur hier.
    connect(s, &SliceModel::frequencyChanged, this, [this](double hz) {
        m_filterPassband->setVfoFrequency(hz);
        m_filterPassband->setHasFrequency(hz > 0.0);
    });

    // Antenna changes → update button labels
    connect(s, &SliceModel::rxAntennaChanged, this, [this](const QString& ant) {
        m_rxAntBtn->setText(ant);
    });
    connect(s, &SliceModel::txAntennaChanged, this, [this](const QString& ant) {
        m_txAntBtn->setText(ant);
    });

    // Lock model → UI sync (S2.9)
    connect(s, &SliceModel::lockedChanged, this, [this](bool locked) {
        m_updatingFromModel = true;
        m_lockBtn->setChecked(locked);
        m_lockBtn->setText(locked
            ? QString::fromUtf8("\xF0\x9F\x94\x92")   // 🔒
            : QString::fromUtf8("\xF0\x9F\x94\x93")); // 🔓
        m_updatingFromModel = false;
    });

    // RIT model → UI sync (S2.8)
    connect(s, &SliceModel::ritEnabledChanged, this, [this](bool on) {
        m_updatingFromModel = true;
        m_ritOnBtn->setChecked(on);
        m_updatingFromModel = false;
    });
    connect(s, &SliceModel::ritHzChanged, this, [this](int hz) {
        m_ritLabel->setText(QStringLiteral("%1%2 Hz")
            .arg(hz >= 0 ? QStringLiteral("+") : QString{})
            .arg(hz));
    });

    // XIT model → UI sync (B6)
    connect(s, &SliceModel::xitEnabledChanged, this, [this](bool on) {
        m_updatingFromModel = true;
        QSignalBlocker bl(m_xitOnBtn);
        m_xitOnBtn->setChecked(on);
        m_updatingFromModel = false;
    });
    connect(s, &SliceModel::xitHzChanged, this, [this](int hz) {
        m_xitLabel->setText(QStringLiteral("%1%2 Hz")
            .arg(hz >= 0 ? QStringLiteral("+") : QString{})
            .arg(hz));
    });

    // Step size model → label sync (Issue #69)
    connect(s, &SliceModel::stepHzChanged, this, [this](int hz) {
        m_stepLabel->setText(QStringLiteral("%1 Hz").arg(hz));
    });

    // NB controls (button + tuning sliders) removed from RxApplet per strict
    // Thetis parity (2026-04-22). NB state is managed via VFO flag chkNB,
    // Setup → DSP → NB/SNB, and the DSP menu bar — not here.

    // ATT/S-ATT — wire to StepAttenuatorController if available
    auto* attCtrl = m_model ? m_model->stepAttController() : nullptr;
    if (attCtrl) {
        // Populate preamp combo from board capabilities when radio is connected.
        // From Thetis console.cs:40755 SetComboPreampForHPSDR().
        if (m_model->connection() && m_model->connection()->isConnected()) {
            const auto& info = m_model->connection()->radioInfo();
            const auto& caps = BoardCapsTable::forBoard(info.boardType);
            const auto preampItems = BoardCapsTable::preampItemsForBoard(
                info.boardType, caps.hasAlexFilters);

            QSignalBlocker blk(m_preampCombo);
            m_preampCombo->clear();
            for (const auto& item : preampItems) {
                m_preampCombo->addItem(QString::fromLatin1(item.label), item.modeInt);
            }

            // Set step att spinbox range from board capabilities.
            // From Thetis setup.cs:15765 udHermesStepAttenuatorData max.
            // HL2 uses signed range (mi0bot setup.cs:16085-16086
            // [v2.10.3.13-beta2] Maximum=32, Minimum=-28); pull both bounds.
            const int maxDb = BoardCapsTable::stepAttMaxDb(
                info.boardType, caps.hasAlexFilters);
            const int minDb = caps.attenuator.minDb;
            m_stepAttSpin->setRange(minDb, maxDb);
            attCtrl->setMinAttenuation(minDb);
            attCtrl->setMaxAttenuation(maxDb);
        }

        connect(m_stepAttSpin, QOverload<int>::of(&QSpinBox::valueChanged),
                this, [attCtrl](int val) {
            attCtrl->setAttenuation(val);
        });

        connect(m_preampCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
                this, [this, attCtrl](int idx) {
            if (idx < 0) { return; }  // guard during clear/repopulate
            int modeInt = m_preampCombo->itemData(idx).toInt();
            attCtrl->setPreampMode(static_cast<PreampMode>(modeInt));
        });

        connect(attCtrl, &StepAttenuatorController::attenuationChanged,
                this, [this](int dB) {
            QSignalBlocker blk(m_stepAttSpin);
            m_stepAttSpin->setValue(dB);
        });

        connect(attCtrl, &StepAttenuatorController::preampModeChanged,
                this, [this](PreampMode mode) {
            QSignalBlocker blk(m_preampCombo);
            int modeInt = static_cast<int>(mode);
            for (int i = 0; i < m_preampCombo->count(); ++i) {
                if (m_preampCombo->itemData(i).toInt() == modeInt) {
                    m_preampCombo->setCurrentIndex(i);
                    return;
                }
            }
        });

        // Helper: pick label text for the current (stepOn, autoOn) tuple.
        //
        // Inspired by mi0bot-Thetis console.cs:21342-21365 [v2.10.3.13-beta2]
        // AutoAttRX1 setter (HL2-only A-ATT label).  Longpath widens the
        // flip to all boards because StepAttenuatorController auto-att is
        // universal (not HL2-gated like mi0bot's is).  Without the widen,
        // non-HL2 users with auto-att enabled would have the same blind
        // spot issue #174 reported on HL2.
        //
        // Preserves "ATT" for preamp-combo mode (stepOn=false), which is
        // the existing Longpath convention across all boards.  mi0bot
        // pins HL2 into the step-att label family even in preamp mode,
        // but in Longpath HL2 users can flip to preamp mode via the
        // step-att toggle, so we keep "ATT" reachable on every board.
        auto attLabelText = [](bool stepOn, bool autoOn) {
            if (!stepOn) {
                return QStringLiteral("ATT");
            }
            return autoOn ? QStringLiteral("A-ATT")
                          : QStringLiteral("S-ATT");
        };

        auto refreshAttLabel = [this, attCtrl, attLabelText]() {
            const bool stepOn = attCtrl->stepAttEnabled();
            const bool autoOn = attCtrl->autoAttEnabled();
            m_attLabel->setText(attLabelText(stepOn, autoOn));
            m_attStack->setCurrentIndex(stepOn ? 1 : 0);
        };

        // React to step-att-enabled changes (ATT ↔ S-ATT/A-ATT mode switch)
        connect(attCtrl, &StepAttenuatorController::stepAttEnabledChanged,
                this, [refreshAttLabel](bool) { refreshAttLabel(); });

        // React to auto-att enable toggles — drives S-ATT ↔ A-ATT on HL2.
        // From mi0bot-Thetis console.cs:21342-21365 [v2.10.3.13-beta2].
        connect(attCtrl, &StepAttenuatorController::autoAttEnabledChanged,
                this, [refreshAttLabel](bool) { refreshAttLabel(); });

        // Sync initial state from controller
        refreshAttLabel();
        {
            QSignalBlocker blk(m_stepAttSpin);
            m_stepAttSpin->setValue(attCtrl->attenuatorDb());
        }
        {
            QSignalBlocker blk(m_preampCombo);
            int modeInt = static_cast<int>(attCtrl->preampMode());
            for (int i = 0; i < m_preampCombo->count(); ++i) {
                if (m_preampCombo->itemData(i).toInt() == modeInt) {
                    m_preampCombo->setCurrentIndex(i);
                    break;
                }
            }
        }

        // Phase 3P-B Task 10: wire per-ADC OVL badges to overloadStatusChanged.
        // The signal is already per-ADC (index 0..2); we drive each badge
        // independently so dual-ADC boards show two discrete indicators.
        connect(attCtrl, &StepAttenuatorController::overloadStatusChanged,
                this, [this](int adcIndex, OverloadLevel level) {
            if (adcIndex < 0 || adcIndex >= 3) { return; }
            QLabel* badge = m_ovlBadges[adcIndex];
            if (!badge) { return; }  // not populated on single-ADC boards
            if (level == OverloadLevel::None) {
                badge->setStyleSheet(QStringLiteral(
                    "QLabel { background: rgba(255,255,255,0.06);"
                    " color: rgba(255,255,255,0.45);"
                    " border: 1px solid rgba(255,255,255,0.12);"
                    " border-radius: 6px; font-size: 9px; font-weight: bold;"
                    " padding: 1px 4px; }"));
            } else if (level == OverloadLevel::Yellow) {
                // §A2 one-off: #FFD700 is standard gold/yellow for ADC overload warning badge.
                // kAmberWarn (#ddbb00) is darker; these are distinct intents.
                badge->setStyleSheet(QStringLiteral(
                    "QLabel { background: rgba(255,200,0,0.20);"
                    " color: %1;"  // Warnung: Bernstein (war Gold #FFD700, eine namenlose Farbe)
                    " border: 1px solid rgba(255,200,0,0.40);"
                    " border-radius: 6px; font-size: 9px; font-weight: bold;"
                    " padding: 1px 4px; }").arg(QLatin1String(Style::kAmberText)));
            } else {  // Red
                // §A2 one-off: #FF6868 is a soft red for ADC overload critical badge.
                // kGaugeDanger (#ff4444) is more saturated; distinct intent.
                badge->setStyleSheet(QStringLiteral(
                    "QLabel { background: rgba(255,90,90,0.25);"
                    " color: %1;"  // kritisch: das Sende-/Gefahrenrot (war #FF6868)
                    " border: 1px solid rgba(255,90,90,0.50);"
                    " border-radius: 6px; font-size: 9px; font-weight: bold;"
                    " padding: 1px 4px; }").arg(QLatin1String(Style::kTxRed)));
            }
        });
    }
}

void RxApplet::disconnectSlice(SliceModel* s)
{
    if (!s) { return; }
    s->disconnect(this);
}

// --- Auto AGC-T visual update (Task 7 — exact match of VfoWidget) ---
void RxApplet::updateAgcAutoVisuals(bool autoOn, float noiseFloorDbm, double offset)
{
    m_autoAgcActive = autoOn;
    m_noiseFloorDbm = noiseFloorDbm;

    if (!m_agcTSlider || !m_agcTContainer) {
        return;
    }

    if (autoOn) {
        // AUTO badge → bright green (active) — only the button illuminates
        // §A2 one-offs: #1b3527 (dark green bg), #adff2f (lime border+text), #1b3527 (hover).
        // Longpath-original active-AUTO palette; not in StyleConstants.
        if (m_agcAutoLabel) {
            m_agcAutoLabel->setStyleSheet(
                QStringLiteral("QPushButton { background: #1b3527; border: 1px solid #c2924f;"  // §A2 one-off
                                "color: #c2924f; font-size: 9px; padding: 0 3px; border-radius: 6px; }"
                                "QPushButton:hover { background: #1b3527; }"));
        }

        // Show info sub-line
        if (m_agcInfoLabel) {
            m_agcInfoLabel->setText(
                QStringLiteral("NF %1 dB \u00b7 offset +%2")
                    .arg(static_cast<int>(noiseFloorDbm))
                    .arg(static_cast<int>(offset)));
            m_agcInfoLabel->show();
        }
    } else {
        // AUTO badge → dim gray (inactive)
        // §A2 one-offs: same #18181a/#445/#556/#adff2f as construction-time style; see above.
        if (m_agcAutoLabel) {
            m_agcAutoLabel->setStyleSheet(
                QStringLiteral("QPushButton { background: #18181a; border: 1px solid #445;"  // §A2 one-off
                                "color: #556; font-size: 9px; padding: 0 3px; border-radius: 6px; }"
                                "QPushButton:hover { border-color: #c2924f; }"));
        }
        if (m_agcInfoLabel) {
            m_agcInfoLabel->hide();
        }
    }
}

// Phase 3P-F Task 4: Per-band antenna populate from AlexController.
//
// Reads the per-band RX and TX antenna assignments from AlexController and
// pushes them into SliceModel so the applet buttons reflect the active band.
// Called at construction and on every PanadapterModel::bandChanged() crossing.
//
// We update the button text directly (in addition to the SliceModel setter)
// because connectSlice() may not have been called yet at construction time —
// the ctor wires the panadapter and populates before setSlice() is called by
// the host widget (which is what drives connectSlice / signal subscriptions).
void RxApplet::populateAntennaButtons(Band band)
{
    if (!m_model || !m_slice) { return; }

    const AlexController& alex = m_model->alexController();

    // RX antenna: AlexController stores 1/2/3; map to "ANT1"/"ANT2"/"ANT3".
    const int rxNum = alex.rxAnt(band);
    const QString rxLabel = QStringLiteral("ANT") + QString::number(rxNum);

    // TX antenna is bound-slice intent, not an AlexController read-back.
    // RadioModel reconciles that intent into Alex on a bound-slice edit,
    // TX handoff, and pre-MOX. Reading stale per-band Alex state here would
    // overwrite the newly bound slice during applet construction.
    const QString txLabel = m_slice->txAntenna();

    // Update button text directly — bypasses the connectSlice() signal chain
    // so the change is immediate regardless of whether the slice is "connected".
    m_rxAntBtn->setText(rxLabel);
    m_txAntBtn->setText(txLabel);

    // RX remains a per-band Alex read-back. TX already came from SliceModel
    // above, so the UI must not write controller state back into its authority.
    if (m_slice->rxAntenna() != rxLabel) {
        m_slice->setRxAntenna(rxLabel);
    }
}

#ifdef LONGPATH_BUILD_TESTS
int RxApplet::stepAttMaxForTest() const
{
    return m_stepAttSpin ? m_stepAttSpin->maximum() : -1;
}

int RxApplet::visibleOvlBadgeCountForTest() const
{
    int count = 0;
    for (int i = 0; i < 3; ++i) {
        if (m_ovlBadges[i]) { ++count; }
    }
    return count;
}

int RxApplet::preampComboItemCountForTest() const
{
    return m_preampCombo ? m_preampCombo->count() : -1;
}

QStringList RxApplet::preampComboLabelsForTest() const
{
    QStringList out;
    if (!m_preampCombo) { return out; }
    for (int i = 0; i < m_preampCombo->count(); ++i) {
        out << m_preampCombo->itemText(i);
    }
    return out;
}

// Phase 3P-F Task 4: parse ANT<n> label from the button text and return n.
// Returns -1 if the button is null or the label does not match "ANT[123]".
int RxApplet::activeRxAntennaForTest() const
{
    if (!m_rxAntBtn) { return -1; }
    const QString text = m_rxAntBtn->text();
    if (text == QStringLiteral("ANT1")) { return 1; }
    if (text == QStringLiteral("ANT2")) { return 2; }
    if (text == QStringLiteral("ANT3")) { return 3; }
    return -1;
}

int RxApplet::activeTxAntennaForTest() const
{
    if (!m_txAntBtn) { return -1; }
    const QString text = m_txAntBtn->text();
    if (text == QStringLiteral("ANT1")) { return 1; }
    if (text == QStringLiteral("ANT2")) { return 2; }
    if (text == QStringLiteral("ANT3")) { return 3; }
    return -1;
}

QString RxApplet::attLabelTextForTest() const
{
    return m_attLabel ? m_attLabel->text() : QString();
}
#endif

// ═══════════════════════════════════════════════════════════════════════
// Erbe der VFO-Flagge (2026-08-18)
// ═══════════════════════════════════════════════════════════════════════
//
// Die Flagge faellt ersatzlos weg. Gezaehlt wurde vorher, wie es der
// Betreiber verlangt hat („Wenn eine der sechs nach dem Umzug in der
// RxApplet doppelt dasteht, sag es vorher"). Ergebnis:
//
//   schon hier, zieht NICHT um   Filtervorwahlen samt Shift→TX,
//                                Panorama, Squelch
//   zieht um                     Lautstaerke + Stumm, Binaural,
//                                die sieben Rauschminderungen,
//                                NB/SNB/ANF/APF, der Schnellregler
//
// EINE UMKEHR, ausdruecklich benannt: bis zum 2026-04-22 stand hier
//
//   „NB controls intentionally absent from RxApplet per strict Thetis
//    parity: Thetis never puts NB controls on a per-slice applet. The
//    valid Thetis surfaces are (1) chkNB tri-state on the VFO flag,
//    (2) Setup → DSP → NB/SNB, (3) the DSP menu bar."
//
// Die Begruendung von damals setzt die Flagge voraus. Ohne sie bleiben
// von den drei genannten Flaechen zwei uebrig, und beide sind
// Einstellungen, keine Bedienung. Der Betreiber hat die Umkehr am
// 2026-08-18 entschieden: „Die Rauschminderung verlieren wäre ein
// Rückschritt, den ich nie bestellt habe."


void RxApplet::buildInheritedRows(QVBoxLayout* col)
{
    // ── Lautstaerke · Stumm · Binaural ───────────────────────────────
    {
        auto* cap = new QLabel(tr("VOLUME"), this);
        cap->setFont(Style::capsFont(cap->font(), Style::kFontCaption));
        cap->setStyleSheet(Style::themed(QStringLiteral(
            "QLabel { color: %1; }").arg(Style::kTextScale)));
        col->addWidget(cap);

        auto* row = new QHBoxLayout;
        row->setSpacing(4);

        auto* lbl = new QLabel(QStringLiteral("AF"), this);
        lbl->setFixedWidth(24);
        lbl->setStyleSheet(Style::themed(QStringLiteral(
            "QLabel { color: %1; font-size: 11px; }").arg(Style::kTextSecondary)));
        row->addWidget(lbl);

        m_afSlider = new QSlider(Qt::Horizontal, this);
        m_afSlider->setRange(0, 100);
        m_afSlider->setValue(50);
        m_afSlider->setFixedHeight(18);
        m_afSlider->setStyleSheet(Style::sliderHStyle());
        m_afSlider->setToolTip(QStringLiteral(
            "Receiver audio level for this slice"));
        row->addWidget(m_afSlider, 1);

        m_afLabel = new QLabel(QStringLiteral("50"), this);
        m_afLabel->setFixedWidth(24);
        m_afLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        m_afLabel->setStyleSheet(Style::themed(QStringLiteral(
            "QLabel { color: %1; font-size: 11px; }").arg(Style::kTextPrimary)));
        row->addWidget(m_afLabel);

        m_muteBtn = greenToggle(QStringLiteral("MUTE"), 46, 20);
        m_muteBtn->setToolTip(QStringLiteral("Silence this slice"));
        row->addWidget(m_muteBtn);

        m_binBtn = greenToggle(QStringLiteral("BIN"), 40, 20);
        m_binBtn->setToolTip(QStringLiteral(
            "Binaural audio — spreads the passband across the stereo image"));
        row->addWidget(m_binBtn);

        col->addLayout(row);
    }

    // ── Rauschminderung ──────────────────────────────────────────────
    //
    // Zwei Reihen zu vier, wie im Zielbild. Die sieben schliessen sich
    // gegenseitig aus: setActiveNr(slot) oder setActiveNr(Off).
    {
        auto* cap = new QLabel(tr("NOISE REDUCTION"), this);
        cap->setFont(Style::capsFont(cap->font(), Style::kFontCaption));
        cap->setStyleSheet(Style::themed(QStringLiteral(
            "QLabel { color: %1; }").arg(Style::kTextScale)));
        col->addWidget(cap);

        // ── Die sieben NR-Knoepfe sind ausgezogen (2026-08-21) ──────
        //
        // NR1 bis NR4, DFNR, BNR und MNR stehen jetzt oben in der
        // Leiste: drei vorne, der Rest im „…". Auf Ansage: „NR1-NR4
        // eben so ... dies sollte nichts rechts in den widgets stehen."
        //
        // Der Rechtsklick auf einen NR-Knopf zeigte die Schnellregler
        // GENAU DIESER Minderung. Die sind vorher mit umgezogen
        // (Commit 76d4e47b) — erst danach durfte hier geschnitten
        // werden, sonst waeren sie unerreichbar geworden.
        //
        // ANF bleibt: das ist ein automatischer Kerbfilter gegen
        // stehende Traeger, keine Rauschminderung. Es stand nur in
        // derselben Reihe.
        auto* r2 = new QHBoxLayout; r2->setSpacing(4);
        m_anfBtn = greenToggle(QStringLiteral("ANF"), -1, 20);
        m_anfBtn->setToolTip(QStringLiteral(
            "Automatic notch filter — removes steady carriers"));
        m_anfBtn->setContextMenuPolicy(Qt::CustomContextMenu);
        r2->addWidget(m_anfBtn);
        col->addLayout(r2);
    }

    // ── Receive leveler (RXL) ────────────────────────────────────────
    //
    // Aus NereusSDR @9f67ed048, dort auf der Flagge (Knopf im DSP-Reiter,
    // Anzeige „RXL +6 dB" in der Kopfzeile). Longpath hat keine Flagge;
    // er steht hier bei der Rauschminderung, in einer eigenen Gruppe, weil
    // er keine ist. Die Zahl ist ein Messwert (Bernstein, Monospace) und
    // ein Strich, solange nichts gemessen wird -- aus, oder eine Betriebsart,
    // die RXL in Ruhe laesst.
    {
        auto* cap = new QLabel(tr("RX LEVELER"), this);
        cap->setFont(Style::capsFont(cap->font(), Style::kFontCaption));
        cap->setStyleSheet(Style::themed(QStringLiteral(
            "QLabel { color: %1; }").arg(Style::kTextScale)));
        col->addWidget(cap);

        auto* row = new QHBoxLayout; row->setSpacing(4);
        m_rxlBtn = greenToggle(QStringLiteral("RXL"), 46, 20);
        m_rxlBtn->setContextMenuPolicy(Qt::CustomContextMenu);
        row->addWidget(m_rxlBtn);

        m_rxlGain = new QLabel(QStringLiteral("\u2014\u2014"), this);
        m_rxlGain->setObjectName(QStringLiteral("RxlGain"));
        m_rxlGain->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        m_rxlGain->setMinimumWidth(52);
        row->addWidget(m_rxlGain);
        row->addStretch(1);
        col->addLayout(row);
    }

    // ── NB · SNB · APF ───────────────────────────────────────────────
    {
        auto* cap = new QLabel(QStringLiteral("NB / SNB / APF"), this);
        cap->setFont(Style::capsFont(cap->font(), Style::kFontCaption));
        cap->setStyleSheet(Style::themed(QStringLiteral(
            "QLabel { color: %1; }").arg(Style::kTextScale)));
        col->addWidget(cap);

        auto* row = new QHBoxLayout; row->setSpacing(4);

        // Dreistufig, nicht an/aus: Aus → NB → NB2 → Aus. Die
        // Beschriftung sagt, was LAEUFT, nicht was ein Klick tut.
        m_nbBtn = greenToggle(QStringLiteral("NB"), 46, 20);
        m_nbBtn->setCheckable(false);   // der Zustand steht im Text
        m_nbBtn->setToolTip(QStringLiteral(
            "Noise blanker — click cycles Off / NB / NB2. "
            "Right-click opens the NB/SNB setup page."));
        m_nbBtn->setContextMenuPolicy(Qt::CustomContextMenu);
        row->addWidget(m_nbBtn);

        m_snbBtn = greenToggle(QStringLiteral("SNB"), 46, 20);
        m_snbBtn->setToolTip(QStringLiteral("Spectral noise blanker"));
        m_snbBtn->setContextMenuPolicy(Qt::CustomContextMenu);
        row->addWidget(m_snbBtn);

        m_apfBtn = greenToggle(QStringLiteral("APF"), 46, 20);
        m_apfBtn->setToolTip(QStringLiteral(
            "Audio peaking filter — narrow peak for CW"));
        m_apfBtn->setContextMenuPolicy(Qt::CustomContextMenu);
        row->addWidget(m_apfBtn);

        m_apfSlider = new QSlider(Qt::Horizontal, this);
        m_apfSlider->setRange(-500, 500);
        m_apfSlider->setValue(0);
        m_apfSlider->setFixedHeight(18);
        m_apfSlider->setStyleSheet(Style::sliderHStyle());
        m_apfSlider->setToolTip(QStringLiteral("APF centre offset (Hz)"));
        row->addWidget(m_apfSlider, 1);

        m_apfLabel = new QLabel(QStringLiteral("0 Hz"), this);
        m_apfLabel->setFixedWidth(44);
        m_apfLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        m_apfLabel->setStyleSheet(Style::themed(QStringLiteral(
            "QLabel { color: %1; font-size: 11px; }").arg(Style::kTextSecondary)));
        row->addWidget(m_apfLabel);

        col->addLayout(row);
    }
}

void RxApplet::wireInheritedRows()
{
    // Lautstaerke
    connect(m_afSlider, &QSlider::valueChanged, this, [this](int v) {
        if (m_afLabel) { m_afLabel->setText(QString::number(v)); }
        if (m_updatingFromModel || !m_slice) { return; }
        m_slice->setAfGain(v);
    });
    connect(m_muteBtn, &QPushButton::toggled, this, [this](bool on) {
        if (m_updatingFromModel || !m_slice) { return; }
        m_slice->setMuted(on);
    });
    connect(m_binBtn, &QPushButton::toggled, this, [this](bool on) {
        if (m_updatingFromModel || !m_slice) { return; }
        m_slice->setBinauralEnabled(on);
    });

    // Rauschminderung — gegenseitig ausschliessend. Ein zweiter Klick
    // auf den laufenden schaltet ihn ab; das ist der einzige Weg zu
    // „keine", ohne einen achten Knopf „AUS" zu bauen.
    // NICHT `slots` nennen: das ist Qts Makro-Schluesselwort, und der
    // Uebersetzer meldet dann „expected unqualified-id" an einer Stelle,
    // an der nichts falsch aussieht.
    // Die NR-Knoepfe sind ausgezogen — ihre Verdrahtung samt
    // Rechtsklick-Schnellreglern liegt jetzt in CommandBar.

    connect(m_anfBtn, &QPushButton::toggled, this, [this](bool on) {
        if (m_updatingFromModel || !m_slice) { return; }
        m_slice->setAnfEnabled(on);
    });
    // Der Knopf trug seit jeher `Qt::CustomContextMenu` (siehe oben),
    // aber nichts haengte daran -- ein Rechtsklick tat nichts.
    connect(m_anfBtn, &QWidget::customContextMenuRequested, this,
            [this](const QPoint& p) {
        emit anfQuickRequested(m_anfBtn ? m_anfBtn->mapToGlobal(p)
                                        : QCursor::pos());
    });

    // NB dreistufig
    connect(m_nbBtn, &QPushButton::clicked, this, [this]() {
        if (!m_slice) { return; }
        switch (m_slice->nbMode()) {
        case NbMode::Off: m_slice->setNbMode(NbMode::NB);  break;
        case NbMode::NB:  m_slice->setNbMode(NbMode::NB2); break;
        default:          m_slice->setNbMode(NbMode::Off); break;
        }
    });
    connect(m_nbBtn, &QWidget::customContextMenuRequested, this,
            [this](const QPoint&) { emit openNbSetupRequested(); });
    connect(m_snbBtn, &QPushButton::toggled, this, [this](bool on) {
        if (m_updatingFromModel || !m_slice) { return; }
        m_slice->setSnbEnabled(on);
    });
    connect(m_snbBtn, &QWidget::customContextMenuRequested, this,
            [this](const QPoint&) { emit openNbSetupRequested(); });
    connect(m_apfBtn, &QPushButton::toggled, this, [this](bool on) {
        if (m_updatingFromModel || !m_slice) { return; }
        m_slice->setApfEnabled(on);
    });

    // RXL. Links: aus, oder die zuletzt gewaehlte Art -- Auto, bis die
    // Einrichtung auf Custom gestellt wurde (NereusSDR VfoWidget
    // [@9f67ed048]). Rechts: die Einrichtung mit allen Reglern.
    connect(m_rxlBtn, &QPushButton::toggled, this, [this](bool on) {
        if (m_updatingFromModel || !m_slice) { return; }
        const RxLevelerMode restored = m_rxlLatched == RxLevelerMode::Off
            ? RxLevelerMode::Auto : m_rxlLatched;
        m_slice->setRxLevelerMode(on ? restored : RxLevelerMode::Off);
    });
    connect(m_rxlBtn, &QWidget::customContextMenuRequested, this,
            [this](const QPoint&) { emit openRxLevelerSetupRequested(); });
    connect(m_apfSlider, &QSlider::valueChanged, this, [this](int hz) {
        if (m_apfLabel) {
            m_apfLabel->setText(QStringLiteral("%1 Hz").arg(hz));
        }
        if (m_updatingFromModel || !m_slice) { return; }
        m_slice->setApfTuneHz(hz);
    });
}

void RxApplet::syncInheritedFromSlice()
{
    if (!m_slice) { return; }
    // m_updatingFromModel setzt der Aufrufer — syncFromModel() haelt
    // die Sperre ueber den ganzen Durchlauf, damit kein Setzer ein
    // Signal ausloest, das denselben Wert zurueckschreibt.
    if (m_afSlider) { m_afSlider->setValue(m_slice->afGain()); }
    if (m_afLabel)  { m_afLabel->setText(QString::number(m_slice->afGain())); }
    if (m_muteBtn)  { m_muteBtn->setChecked(m_slice->muted()); }
    if (m_binBtn)   { m_binBtn->setChecked(m_slice->binauralEnabled()); }

    if (m_anfBtn) { m_anfBtn->setChecked(m_slice->anfEnabled()); }

    if (m_nbBtn) {
        switch (m_slice->nbMode()) {
        case NbMode::NB:  m_nbBtn->setText(QStringLiteral("NB"));  break;
        case NbMode::NB2: m_nbBtn->setText(QStringLiteral("NB2")); break;
        default:          m_nbBtn->setText(QStringLiteral("NB"));  break;
        }
        // Der Rahmen sagt „laeuft", der Text sagt „welches".
        m_nbBtn->setProperty("active", m_slice->nbMode() != NbMode::Off);
        m_nbBtn->style()->unpolish(m_nbBtn);
        m_nbBtn->style()->polish(m_nbBtn);
    }
    if (m_snbBtn)    { m_snbBtn->setChecked(m_slice->snbEnabled()); }
    if (m_apfBtn)    { m_apfBtn->setChecked(m_slice->apfEnabled()); }
    if (m_apfSlider) { m_apfSlider->setValue(m_slice->apfTuneHz()); }

    if (m_slice->rxLevelerMode() != RxLevelerMode::Off) {
        m_rxlLatched = m_slice->rxLevelerMode();
    }
    if (m_rxlBtn) {
        m_rxlBtn->setChecked(m_slice->rxLevelerMode() != RxLevelerMode::Off);
    }
    refreshRxlReadout();
}

// Was RXL gerade tut, in ganzen dB wie upstream der Anhaenger auf der
// Flagge (VfoWidget::rxlTagText [@9f67ed048]): + hebt, − (ein echtes
// Minus) senkt. Ein Strich, solange nichts gemessen wird.
void RxApplet::refreshRxlReadout()
{
    if (!m_rxlGain || !m_rxlBtn) { return; }
    const bool on = m_slice && m_slice->rxLevelerMode() != RxLevelerMode::Off;
    const bool levels = on && RxLeveler::modeAllows(m_slice->dspMode());

    QString tip = QStringLiteral(
        "RX Leveler: evens out how loud each voice is on a net. Left-click turns it on or off. "
        "Right-click opens mode, listening target and maximum boost. "
        "Separate from the TX Leveler.");
    if (m_slice && !RxLeveler::modeAllows(m_slice->dspMode())) {
        tip += QStringLiteral(
            " Bypassed in this mode, so CW, FM, and digital audio stay unaltered.");
    }
    m_rxlBtn->setToolTip(tip);

    QString text = QStringLiteral("\u2014\u2014");
    QString ink = QString::fromLatin1(Style::kTextInactive);
    QString readTip = on
        ? QStringLiteral("RXL levels voice modes (LSB, USB, DSB, AM, SAM). In this mode the audio "
                         "is left as it is.")
        : QStringLiteral("RXL is off.");
    if (levels) {
        const double dB = m_slice->rxLevelerGainDb();
        const long whole = std::isfinite(dB) ? std::lround(dB) : 0;
        QString number = QString::number(std::labs(whole));
        if (whole > 0) {
            number.prepend(QLatin1Char('+'));
        } else if (whole < 0) {
            number.prepend(QChar(0x2212));  // a real minus sign
        }
        text = QStringLiteral("%1 dB").arg(number);
        ink = QString::fromLatin1(whole == 0 ? Style::kTextSecondary : Style::kAmberText);
        readTip = whole > 0
            ? tr("RXL is turning this signal up %1 dB.").arg(whole)
            : whole < 0 ? tr("RXL is turning this signal down %1 dB.").arg(-whole)
                        : tr("RXL is leaving this signal's level as it is.");
    }
    const QString sheet = Style::themed(QStringLiteral(
        "QLabel { color: %1; font-family: " LP_MONO_QSS "; font-size: 11px; }").arg(ink));
    if (m_rxlGain->styleSheet() != sheet) {
        m_rxlGain->setStyleSheet(sheet);
    }
    if (m_rxlGain->text() != text) {
        m_rxlGain->setText(text);
    }
    m_rxlGain->setToolTip(readTip);
    m_rxlGain->setAccessibleName(readTip);
}


// ── Spalten nebeneinander oder untereinander ─────────────────────────
//
// Unter kStackColumnsBelowPx (die Applet-Spalte des Betreibers ist
// 268 px breit) stehen die beiden Spalten untereinander; darueber
// nebeneinander im Verhaeltnis 2:3 wie bei AetherSDR.
void RxApplet::resizeEvent(QResizeEvent* e)
{
    AppletWidget::resizeEvent(e);
    applyColumnDirection();
}

void RxApplet::applyColumnDirection()
{
    if (!m_columns) { return; }
    const bool stacked = width() < kStackColumnsBelowPx;
    const QBoxLayout::Direction want = stacked ? QBoxLayout::TopToBottom
                                               : QBoxLayout::LeftToRight;
    if (m_columns->direction() == want) { return; }
    m_columns->setDirection(want);
    // Untereinander bekommt keine Spalte "Stretch" — sonst zoege die
    // rechte (3) die Reihen der linken auseinander.
    for (int i = 0; i < m_columns->count(); ++i) {
        m_columns->setStretch(i, stacked ? 0 : (i == 0 ? 0 : 3));
    }
}

// ---------------------------------------------------------------------------
// FM-Rauschsperre am SQL-Regler (2026-09-27).
// From Thetis console.cs:47225-47235 [@852bf0e]:
//   if (_rx1_dsp_mode == DSPMode.FM) //FM Squelch
//     //nValue = ptbSquelch.Value; // 0-100
//     //[2.10.3.5]MW0LGE convert to a 0-100 scale from a -160 to 0 scale
//     nValue = (int)(((ptbSquelch.Value + 160) / 160f) * 100f);
//     FMSquelchThreshold = (float)Math.Pow(10.0, -2.0 * nValue / 100.0);
// Longpaths Regler laeuft schon auf der 0-100-Skala (wie nValue);
// SliceModel haelt sie als Daempfung -0,4*n, also 0 .. -40. Die Abbildung
// auf die WDSP-Schwelle macht ALLEIN RxChannel::fmsqThresholdForWdsp —
// bis zum 2026-10-21 rechnete dort ein `10^(dB/20)`, das nur ZUSAMMEN mit
// diesen -0,4 Thetis' Zahl ergab und einzeln keinen Sinn hatte; das steht
// jetzt dort begruendet. Thetis' eigene Reglerstellung -160..0 wird hier
// absichtlich nicht nachgebaut: ihre Umrechnung schneidet auf Ganzzahlen
// ab und ist nicht umkehrbar (Stellung -156,8 kommt als n = 1 heraus,
// nicht als 2 — am 2026-10-21 im Pruefstand gemessen), und gespeicherte
// Empfangsprofile tragen unsere Zahlen schon.
// ---------------------------------------------------------------------------
double RxApplet::fmSquelchDbFromSlider(int n)
{
    return -0.4 * static_cast<double>(qBound(0, n, 100));
}

int RxApplet::fmSquelchSliderFromDb(double dB)
{
    return qBound(0, qRound(-dB / 0.4), 100);
}

void RxApplet::syncSquelchFromModel()
{
    if (!m_slice || !m_sqlBtn || !m_sqlSlider) { return; }
    const bool fm = m_slice->dspMode() == DSPMode::FM;
    {
        QSignalBlocker bl(m_sqlBtn);
        m_sqlBtn->setChecked(fm ? m_slice->fmsqEnabled() : m_slice->ssqlEnabled());
    }
    applySqlModeVisuals();
}

// ── Auto-SQL (2026-11-08) ───────────────────────────────────────────
void RxApplet::setAutoSqlVerfuegbar(std::function<bool()> verfuegbar)
{
    m_autoSqlVerfuegbar = std::move(verfuegbar);
    applySqlModeVisuals();
}

void RxApplet::setAutoSqlMarge(int db)
{
    m_autoSqlMarge = std::clamp(db, FlexAutoRauschsperre::kMargeMinDb,
                                FlexAutoRauschsperre::kMargeMaxDb);
    applySqlModeVisuals();
}

void RxApplet::setAutoSqlStand(double rauschDbm, int stufe)
{
    m_autoSqlRauschDbm = rauschDbm;
    m_autoSqlStufe     = stufe;
    applySqlModeVisuals();
}

bool RxApplet::autoSqlAngeboten() const
{
    return m_autoSqlVerfuegbar && m_autoSqlVerfuegbar();
}

bool RxApplet::autoSqlAktiv() const
{
    return m_slice && m_slice->dspMode() != DSPMode::FM
        && m_slice->ssqlEnabled() && m_slice->ssqlAuto()
        && autoSqlAngeboten();
}

void RxApplet::applySqlModeVisuals()
{
    if (!m_sqlBtn || !m_sqlSlider) { return; }
    const bool angeboten = autoSqlAngeboten();
    const bool automatik = autoSqlAktiv();
    const bool fm = m_slice && m_slice->dspMode() == DSPMode::FM;
    m_sqlBtn->setText(automatik ? QStringLiteral("AUTO") : QStringLiteral("SQL"));
    {
        QSignalBlocker bl(m_sqlSlider);
        if (automatik) {
            m_sqlSlider->setRange(FlexAutoRauschsperre::kMargeMinDb,
                                  FlexAutoRauschsperre::kMargeMaxDb);
            m_sqlSlider->setValue(m_autoSqlMarge);
        } else {
            m_sqlSlider->setRange(0, 100);
            if (m_slice) {
                m_sqlSlider->setValue(fm ? fmSquelchSliderFromDb(m_slice->fmsqThresh())
                                         : qRound(m_slice->ssqlThresh()));
            }
        }
    }
    // Die Skala der Maschine sichtbar machen: Stufe 90 ist -70 dBm.
    // Ohne diese Zeile sieht „90" aus wie neunzig Prozent von etwas.
    if (!angeboten || fm) {
        m_sqlBtn->setToolTip(QString());
        m_sqlSlider->setToolTip(QString());
        return;
    }
    m_sqlBtn->setToolTip(QStringLiteral(
        "Squelch: Off, SQL (manual level), AUTO (follows the measured noise)"));
    if (automatik) {
        QString t = QStringLiteral("Auto squelch: %1 dB above the noise")
                        .arg(m_autoSqlMarge);
        if (m_autoSqlStufe >= 0) {
            t += QStringLiteral("\nNoise %1 dBm, level %2 (%3 dBm)")
                     .arg(m_autoSqlRauschDbm, 0, 'f', 1)
                     .arg(m_autoSqlStufe)
                     .arg(FlexAutoRauschsperre::dbmFuerStufe(m_autoSqlStufe), 0, 'f', 0);
        }
        m_sqlSlider->setToolTip(t);
    } else if (m_slice) {
        const int stufe = qRound(m_slice->ssqlThresh());
        m_sqlSlider->setToolTip(QStringLiteral("Squelch level %1 (%2 dBm)")
                                    .arg(stufe)
                                    .arg(FlexAutoRauschsperre::dbmFuerStufe(stufe), 0, 'f', 0));
    }
}

} // namespace Longpath
