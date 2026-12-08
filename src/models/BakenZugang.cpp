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
#include "core/CatRigConnection.h"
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

BakenAktivZugang bakenAktivZugang(RadioModel* model)
{
    const QPointer<RadioModel> m(model);
    BakenAktivZugang z;
    z.scheibe = [m]() -> SliceModel* { return m ? m->activeSlice() : nullptr; };
    z.kannNicht = [m] {
        // An der FLEX tastet die Mikrofontaste am Geraet vorbei an
        // Longpath: sie saehe auf der Bakenfrequenz, bevor jemand
        // zurueckstimmen koennte.
        if (m && m->istFlexVerbunden()) {
            return QStringLiteral("On a FLEX use the second receiver");
        }
        if (!m || !m->isConnected()) { return QStringLiteral("Radio not connected"); }
        if (qobject_cast<const CatRigConnection*>(m->connection())) {
            return QStringLiteral("Not available over CAT");
        }
        return QString();
    };
    z.abgriff = [m](AudioTapRing* ring, int sliceId) {
        if (m && m->audioEngine()) { m->audioEngine()->setBakenTap(ring, sliceId); }
    };
    z.leihe = [m](int sliceId, std::function<void()> zurueck) {
        if (m) { m->leiheScheibe(sliceId, std::move(zurueck)); }
    };
    z.sendet = [m] { return m && m->mox(); };
    return z;
}

} // namespace Longpath
