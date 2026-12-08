// =================================================================
// src/models/BakenZugang.cpp  (Longpath)
// =================================================================
// no-port-check: Longpath-eigen. Beschreibung: BakenZugang.h.
//
// =================================================================
// Modification history (Longpath):
//   2026-12-08 — Original fuer Longpath von Martin Fischer (OE5SOS),
//                 KI-gestuetzt ueber Anthropic Claude.
// =================================================================

#include "models/BakenZugang.h"

#include "core/AudioEngine.h"
#include "models/RadioModel.h"

#include <QPointer>

namespace Longpath {

BakenZweitZugang bakenZweitZugang(RadioModel* model)
{
    const QPointer<RadioModel> m(model);
    BakenZweitZugang z;
    z.kann = [m] {
        return m && m->istFlexVerbunden() && m->kannLauschen() && m->lauschPlaetze() > 0;
    };
    z.wunschHz = [m] { return m ? m->lauschWunschHz(0) : 0.0; };
    z.setze = [m](double hz) { return m && m->setLauschfrequenzHz(0, hz); };
    z.abgriff = [m](AudioTapRing* ring) {
        if (m && m->audioEngine()) { m->audioEngine()->setFt8LauschTap(0, ring); }
    };
    // flexSendetGerade(): auch die Taste am Mikrofon oder ein anderer Client.
    z.sendet = [m] { return m && (m->mox() || m->flexSendetGerade()); };
    return z;
}

} // namespace Longpath
