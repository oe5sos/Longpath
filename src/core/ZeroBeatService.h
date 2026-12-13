#pragma once
// =================================================================
// src/core/ZeroBeatService.h  (Longpath)
//
// Ported from Thetis [v2.10.3.15]:
//   Project Files/Source/Console/console.cs
//     btnZeroBeat_Click (36095-36182): the dial or RIT move (36174-36181)
//     zero_beat_rit / ZeroBeatRIT (12165-12170)
//   via NereusSDR @3343f8bcb (PR #858, Simo IU3QEZ, 2026-12-07/08).
//
// Original licence from the Thetis source file is included below,
// verbatim, with // --- From [filename] --- marker per
// CLAUDE.md "Byte-for-byte headers and multi-file attribution".
//
// Modification history (Longpath):
//   2026-12-13 — Reimplemented for Longpath by Martin Fischer (OE5SOS),
//                AI-assisted via Anthropic Claude (Claude Code): the
//                measurement from the slice's audio instead of a spectrum
//                capture (see below), the apply step as Thetis.
// =================================================================

// --- From console.cs ---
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
// ApacheLabs G2E support added throughout Thetis in various files, all changes marked  //N1GP G2E added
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
//
//////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Final modifictions by MW0LGE Richard Samphire - 19th April 2026
// Nothing further added by him after this date, and his repo is now in archive https://github.com/ramdor/Thetis
//////////////////////////////////////////////////////////////////////////////////////////////////////////////////

// Migrated to VS2026 - 18/12/25 MW0LGE v2.10.3.12

// Zero beat (2026-12-13): „0 Beat" stellt die Scheibe so, dass das
// staerkste Signal im Filter auf der Zieltonlage der Betriebsart landet
// -- in CW/USB/LSB die CW-Tonhoehe, in DIGU 1500 Hz, in DIGL 2210 Hz,
// sonst die Mitte des Durchlasses. Die Rechnung (Spitze suchen, Tabelle
// je Betriebsart) ist ZeroBeat.{h,cpp}, aus NereusSDR @3343f8bcb
// uebernommen, dort aus Thetis btnZeroBeat_Click / FindPeakFreqInPassband.
//
// ── Warum aus dem Ton und nicht aus dem Spektrum ─────────────────────
// NereusSDR nimmt ein eigenes Spektrum vom Empfaenger. Longpath laeuft
// auch an der Flex, die ihr Spektrum selbst rechnet und keine Rohdaten
// liefert. Der Ton der Scheibe kommt aber von JEDEM Geraet gleich an.
// Ein Signal auf RF = Skala + f klingt im oberen Seitenband mit f Hz,
// im unteren mit -f -- genau die Ablage zur Skala, die findPeakHz
// braucht. Darum wird das Tonspektrum gespiegelt zu einem Bild mit
// 0 Hz in der Mitte gelegt, und der Filter der Scheibe schneidet die
// richtige Seite heraus.
//
// Folge: AM, SAM und FM gehen so nicht -- der Traeger liegt dort bei
// 0 Hz im Ton und ist weg. request() sagt das, statt falsch zu stellen.
//
// Gemittelt wird wie in NereusSDR ueber vier Fenster mit halber
// Ueberlappung (kAverageFrames, kFramesPerWindow): 4096 Punkte bei
// 12 kHz (2,9 Hz je Bin), zusammen 0,85 s Ton.
//
// Modification history (Longpath):
//   2026-12-13 — Original fuer Longpath von Martin Fischer (OE5SOS),
//                KI-gestuetzt ueber Anthropic Claude (Claude Code).
//                Anwenden (Skala oder RIT, Schluessel ZeroBeatRIT) wie
//                NereusSDR ZeroBeatService::searchAverage @3343f8bcb,
//                dort aus Thetis console.cs:36174-36181 [v2.10.3.15].
// =================================================================

#include <QObject>
#include <QPointer>
#include <QString>
#include <QTimer>
#include <QVector>

#include <memory>

namespace Longpath {

class AudioTapRing;
class Mono12k;
class RadioModel;
class SliceModel;

class ZeroBeatService : public QObject {
    Q_OBJECT
public:
    // Thetis zero_beat_rit (console.cs:12165), Setup "Zero Beat - RIT":
    // "True" verschiebt RIT und schaltet sie ein, "False" (ab Werk) die Skala.
    static constexpr const char* kZeroBeatRitKey = "ZeroBeatRIT";
    static constexpr int kFftSize      = 4096;     // bei 12 kHz: 2,93 Hz je Bin
    static constexpr int kAverageFrames = 4;       // wie NereusSDR
    static constexpr int kHop          = kFftSize / 2;   // kFramesPerWindow = 2
    static constexpr int kTimeoutMs    = 3000;

    explicit ZeroBeatService(RadioModel* model, QObject* parent = nullptr);
    ~ZeroBeatService() override;

    // Zero beat auf `slice`. Leer: die Messung laeuft, finished() folgt.
    // Sonst der Grund, warum nichts geschieht (kein finished()).
    QString request(SliceModel* slice);
    bool busy() const { return m_busy; }

    // Pruefstand: Ton direkt einspeisen (12 kHz mono), ohne AudioEngine.
    void feedMonoForTest(const float* mono, int n) { fuettere(mono, n); }

    // Die Rechnung ohne Messung: Tonspektrum (Leistung je Bin, 0 bis
    // 6 kHz, kFftSize/2+1 Werte) -> Verschiebung in Hz, oder false.
    static bool rechne(const QVector<double>& tonLeistung, int dspMode,
                       int filterLowHz, int filterHighHz, int cwPitchHz,
                       int* deltaHz);

signals:
    // `found`: eine Spitze im Durchlass, die Scheibe um `deltaHz` verschoben
    // (Skala, oder RIT mit ZeroBeatRIT; eine gesperrte Skala bleibt stehen).
    void finished(int sliceIndex, bool found, int deltaHz);

private:
    void pumpe();
    void fuettere(const float* mono, int n);
    void auswerten();
    void ende(bool found, int deltaHz);

    QPointer<RadioModel> m_model;
    QPointer<SliceModel> m_slice;
    int m_sliceIndex{-1};
    bool m_busy{false};
    std::unique_ptr<AudioTapRing> m_ring;
    std::unique_ptr<Mono12k> m_mono;
    QTimer m_pumpe;
    QTimer m_zeit;
    QVector<float>  m_ton;        // gesammelter Ton, 12 kHz
    QVector<double> m_summe;      // Leistung je Bin, aufsummiert
    int m_fenster{0};
};

} // namespace Longpath
