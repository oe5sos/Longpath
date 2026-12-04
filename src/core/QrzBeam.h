#pragma once
// SPDX-License-Identifier: GPL-3.0-or-later
// =================================================================
// src/core/QrzBeam.h  (Longpath)
// =================================================================
//
// Where QRZ puts a station, and the beam heading to it from this
// station's grid square.
//
// --- From NereusSDR src/core/QrzBeam.{h,cpp} [@5948bb241] ---
//
//   Copyright (C) 2026  J.J. Boyd (KG4VCF)
//       — NereusSDR, https://github.com/boydsoftprez/NereusSDR
//         (GPL-3.0-or-later), PR #824, NereusSDR v2026.12.0. The upstream
//         file is marked "NereusSDR-original" (no Thetis code in it).
//
//   Ported: position() (lat/lon when both read and are not both 0, else
//   the grid square's centre, else none), aim(), aimText().
//   Not ported: awaitPosition() and the 3 s wait. It serves upstream's
//   SpotBeamTurner, which Longpath does not have: here a spot's "Turn
//   rotor to" goes to the Rotor/Log panel, whose own QRZ lookup already
//   moves the target from the country centre to the QRZ locator.
//   The great-circle maths are Longpath's (BeamHeading, Maidenhead)
//   instead of upstream's GreatCircle; see the provenance sheet.
//
// =================================================================
// Modification history (Longpath):
//   2026-12-04 — Ported from NereusSDR by Martin Fischer (OE5SOS),
//                 AI-assisted via Anthropic Claude Code.
// =================================================================

#include "core/CallsignInfo.h"

#include <QLocale>
#include <QString>

#include <optional>

namespace Longpath {

struct GeoPoint {
    double latitudeDeg{0.0};
    double longitudeDeg{0.0};
};

namespace QrzBeam {

// The station's position: QRZ's lat/lon when both are there and in
// range (both exactly 0 is a blank location — CallsignInfo::hasLatLon is
// false for it), else the centre of its grid square, else none.
std::optional<GeoPoint> position(const CallsignInfo& info);

struct Aim {
    double shortPathDeg{0.0};  // 0 to under 360
    double longPathDeg{0.0};   // 0 to under 360
    double distanceKm{0.0};    // short path
};

// The heading from the centre of `stationGrid` to `to`; none when the
// grid square is empty or cannot be read.
std::optional<Aim> aim(const QString& stationGrid, const GeoPoint& to);

// "Beam 47° (long path 227°), 7,420 km (4,610 mi)": whole degrees and
// whole kilometres and miles, with the locale's thousands separators.
QString aimText(const Aim& aim, const QLocale& locale = QLocale());

} // namespace QrzBeam
} // namespace Longpath
