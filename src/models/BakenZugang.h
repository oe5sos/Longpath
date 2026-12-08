#pragma once

// =================================================================
// src/models/BakenZugang.h  (Longpath)
// =================================================================
// no-port-check: Longpath-eigen.
//
// Die Verdrahtung der Bakenmonitor-Empfaenger (core/BakenEmpfang*.h) auf
// RadioModel.  Die Empfaenger selbst kennen RadioModel nicht und lassen
// sich darum ohne Geraet pruefen.
//
// =================================================================
// Modification history (Longpath):
//   2026-12-08 — Original fuer Longpath von Martin Fischer (OE5SOS),
//                 KI-gestuetzt ueber Anthropic Claude.
// =================================================================

#include "core/BakenEmpfangZweit.h"
#include "models/BakenEmpfangAktiv.h"

namespace Longpath {

class RadioModel;

/// Zugang zum zweiten Empfaenger (FLEX-Lauschscheibe, Platz 0).
BakenZweitZugang bakenZweitZugang(RadioModel* model);

/// Zugang zur aktiven Scheibe (nicht an der FLEX, nicht ueber CAT).
BakenAktivZugang bakenAktivZugang(RadioModel* model);

} // namespace Longpath
