// SPDX-License-Identifier: GPL-3.0-or-later
// =================================================================
// src/core/QrzBeam.cpp  (Longpath)
// =================================================================
//
// --- From NereusSDR src/core/QrzBeam.cpp [@5948bb241] ---
//
//   Copyright (C) 2026  J.J. Boyd (KG4VCF)
//       — NereusSDR, https://github.com/boydsoftprez/NereusSDR
//         (GPL-3.0-or-later), PR #824, NereusSDR v2026.12.0.
//
// =================================================================
// Modification history (Longpath):
//   2026-12-04 — Ported from NereusSDR by Martin Fischer (OE5SOS),
//                 AI-assisted via Anthropic Claude Code. See QrzBeam.h.
// =================================================================

#include "core/QrzBeam.h"

#include "core/BeamHeading.h"
#include "core/Maidenhead.h"

#include <cmath>

namespace Longpath::QrzBeam {

namespace {

// One international mile in kilometres (exact by definition, 1959).
constexpr double kKmPerMile = 1.609344;

int wholeDegrees(double deg)
{
    int whole = static_cast<int>(std::lround(deg));
    if (whole >= 360) {
        whole -= 360;
    }
    return whole;
}

std::optional<GeoPoint> gridCentre(const QString& grid)
{
    const QString g = grid.trimmed();
    if (!isValidGridSquare(g)) {
        return std::nullopt;
    }
    GeoPoint p;
    calculateLatLonFromGridSquare(g, p.latitudeDeg, p.longitudeDeg);
    return p;
}

} // namespace

std::optional<GeoPoint> position(const CallsignInfo& info)
{
    if (info.hasLatLon && std::isfinite(info.latitude) && std::isfinite(info.longitude)
        && std::abs(info.latitude) <= 90.0 && std::abs(info.longitude) <= 180.0
        && !(info.latitude == 0.0 && info.longitude == 0.0)) {
        return GeoPoint{info.latitude, info.longitude};
    }
    return gridCentre(info.grid);
}

std::optional<Aim> aim(const QString& stationGrid, const GeoPoint& to)
{
    const std::optional<GeoPoint> station = gridCentre(stationGrid);
    if (!station) {
        return std::nullopt;
    }
    const BeamHeading::GreatCircle gc = BeamHeading::greatCircle(
        station->latitudeDeg, station->longitudeDeg, to.latitudeDeg, to.longitudeDeg);
    Aim a;
    a.shortPathDeg = gc.bearingDeg;
    a.longPathDeg = BeamHeading::longPath(gc.bearingDeg);
    a.distanceKm = gc.km;
    return a;
}

QString aimText(const Aim& a, const QLocale& locale)
{
    const QString degree(QChar(0x00B0));
    const auto km = static_cast<qlonglong>(std::llround(a.distanceKm));
    const auto mi = static_cast<qlonglong>(std::llround(a.distanceKm / kKmPerMile));
    return QStringLiteral("Beam %1%2 (long path %3%2), %4 km (%5 mi)")
        .arg(QString::number(wholeDegrees(a.shortPathDeg)), degree,
             QString::number(wholeDegrees(a.longPathDeg)), locale.toString(km),
             locale.toString(mi));
}

} // namespace Longpath::QrzBeam
