// no-port-check: Longpath-original, no Thetis logic.
// =================================================================
// src/core/HoehenprofilAbfrage.cpp  (Longpath) -- siehe .h.
// =================================================================
//
// Modification history (Longpath):
//   2026-12-12  AI (Anthropic Claude Code). Original.

#include "core/HoehenprofilAbfrage.h"

#include "core/AppSettings.h"

#include <cmath>

namespace Longpath {

namespace {

// Dieselben Schluessel wie HoehenprofilFenster.
constexpr auto kKeyHeim   = "ProfileAntennaHome";
constexpr auto kKeyGipfel = "ProfileAntennaSummit";
constexpr auto kKeyGegen  = "ProfileAntennaOther";

double gemerkt(const char* key, double vorgabe)
{
    bool ok = false;
    const double v = AppSettings::instance()
                         .value(QString::fromLatin1(key), QString::number(vorgabe))
                         .toString().toDouble(&ok);
    return ok && v >= 0.0 && v <= 500.0 ? v : vorgabe;
}

QString endeName(const SotaGipfelVerzeichnis::Ende& e)
{
    if (e.gipfel) {
        return e.g.name.isEmpty() ? e.g.ref : e.g.ref + QLatin1Char(' ') + e.g.name;
    }
    return e.locator;
}

QString endeHerkunft(const SotaGipfelVerzeichnis::Ende& e)
{
    if (e.gipfel) {
        return QStringLiteral("%1, %2, from the SOTA database (%3 m)")
            .arg(endeName(e), e.g.locator).arg(e.g.altM);
    }
    return QStringLiteral("centre of locator %1 (%2)")
        .arg(e.locator, Hoehenprofil::locatorGenauigkeit(e.locator));
}

} // namespace

// Vorgaben wie HoehenprofilFenster::vorgabeEigene / vorgabeGegen.
double HoehenprofilAbfrage::gemerkteEigene(bool gipfel)
{
    return gipfel ? gemerkt(kKeyGipfel, 5.0) : gemerkt(kKeyHeim, 10.0);
}

double HoehenprofilAbfrage::gemerkteGegen()
{
    return gemerkt(kKeyGegen, 10.0);
}

HoehenprofilAbfrage::HoehenprofilAbfrage(QObject* parent)
    : QObject(parent)
{
    connect(&m_abruf, &HoehenAbruf::fertig, this,
            [this](const QString& key, const QVector<double>& h) {
        if (key != m_schluessel) { return; }
        m_schluessel.clear();
        rechnenMit(h);
    });
    connect(&m_abruf, &HoehenAbruf::fehler, this, [this](const QString& key, const QString& text) {
        if (key != m_schluessel) { return; }
        m_schluessel.clear();
        emit fehlschlag(QStringLiteral("Couldn't fetch the terrain heights. %1").arg(text));
    });
    connect(&m_abruf, &HoehenAbruf::fortschritt, this, [this](int erledigt, int gesamt) {
        if (erledigt < gesamt) {
            emit zwischenstand(QStringLiteral("Fetching heights from OpenTopoData… %1 of %2 points")
                                   .arg(erledigt).arg(gesamt));
        }
    });
    SotaGipfelVerzeichnis& v = SotaGipfelVerzeichnis::instanz();
    const auto gipfel = [this](const QString&) { if (m_wartetGipfel) { weiter(); } };
    connect(&v, &SotaGipfelVerzeichnis::gipfelBekannt, this, gipfel);
    connect(&v, &SotaGipfelVerzeichnis::gipfelFehler, this, gipfel);
}

void HoehenprofilAbfrage::start(const LogEntry& e, const QString& ersatz, double antA, double antB)
{
    m_entry = e;
    m_ersatz = ersatz;
    m_antA = antA;
    m_antB = antB;
    m_schluessel.clear();
    weiter();
}

void HoehenprofilAbfrage::weiter()
{
    m_wartetGipfel = false;
    SotaGipfelVerzeichnis& v = SotaGipfelVerzeichnis::instanz();
    const QString call = m_entry.call.trimmed().toUpper();
    if (Hoehenprofil::profilFrequenzMHz(m_entry.band, m_entry.freqMHz) <= 0.0) {
        emit fehlschlag(QStringLiteral("Path profiles are for 2 m, 70 cm and 23 cm contacts."));
        return;
    }
    // Wie HoehenprofilFenster::neuAufbauen: ein Gipfel, der noch nicht
    // nachgeschlagen ist, wird erst gefragt.
    QStringList offen, hinweise;
    for (const QString& ref : {m_entry.mySotaRef, m_entry.sotaRef}) {
        const QString r = SotaGipfelVerzeichnis::normalisiere(ref);
        SotaGipfel g;
        if (r.isEmpty() || v.finde(r, g)) { continue; }
        if (v.istUnbekannt(r)) {
            hinweise << QStringLiteral("%1 is not in the SOTA summit list").arg(r);
            continue;
        }
        v.anfragen(r);
        if (v.wartet(r)) {
            offen << r;
        } else if (!v.finde(r, g)) {
            hinweise << QStringLiteral("couldn't look up %1").arg(r);
        }
    }
    if (!offen.isEmpty()) {
        m_wartetGipfel = true;
        emit zwischenstand(QStringLiteral("Looking up %1 in the SOTA database…")
                               .arg(offen.join(QStringLiteral(", "))));
        return;
    }
    m_a = v.eigenesEnde(m_entry, m_ersatz);
    m_b = v.gegenEnde(m_entry);
    if (!m_b.gueltig) {
        emit fehlschlag(QStringLiteral("No position for %1 — the profile needs their locator "
                                       "(GRIDSQUARE) or their summit (SOTA_REF).").arg(call));
        return;
    }
    if (!m_a.gueltig) {
        emit fehlschlag(QStringLiteral("No position of your own for this contact — it needs "
                                       "MY_GRIDSQUARE or MY_SOTA_REF, or your locator under Setup."));
        return;
    }
    // Antennen: uebergebene Werte werden gemerkt wie im Fenster.
    AppSettings& s = AppSettings::instance();
    if (m_antA >= 0.0 && m_antA <= 500.0) {
        s.setValue(QString::fromLatin1(m_a.gipfel ? kKeyGipfel : kKeyHeim), QString::number(m_antA));
    } else {
        m_antA = gemerkteEigene(m_a.gipfel);
    }
    if (m_antB >= 0.0 && m_antB <= 500.0) {
        s.setValue(QString::fromLatin1(kKeyGegen), QString::number(m_antB));
    } else {
        m_antB = gemerkteGegen();
    }
    const double km = Hoehenprofil::grosskreisKm(m_a.lat, m_a.lon, m_b.lat, m_b.lon);
    if (km < 0.5) {
        emit fehlschlag(QStringLiteral("Both ends are at the same place — nothing to draw."));
        return;
    }
    m_weg = HoehenAbruf::Weg{m_a.lat, m_a.lon, m_b.lat, m_b.lon, Hoehenprofil::punktzahlFuer(km)};
    const double f = Hoehenprofil::profilFrequenzMHz(m_entry.band, m_entry.freqMHz);
    m_quelle = QStringLiteral(
        "Heights: EU-DEM 25 m / SRTM 90 m via OpenTopoData, %1 points · Earth curvature "
        "with k = 4/3 · %2 MHz · dashed: horizon rays of both stations\n"
        "Your position: %3 · theirs: %4")
        .arg(m_weg.punkte).arg(f, 0, 'f', 3).arg(endeHerkunft(m_a), endeHerkunft(m_b));
    if (!m_a.gipfel || !m_b.gipfel) {
        m_quelle += QStringLiteral("\nShaded: terrain within the accuracy of a locator — "
                                   "the station may stand anywhere there, so it counts "
                                   "neither for the verdict nor for the horizon rays.");
    }
    QVector<double> h;
    if (m_abruf.ausCache(m_weg, h) && h.size() == m_weg.punkte) {
        rechnenMit(h);
        return;
    }
    m_schluessel = HoehenAbruf::schluessel(m_weg);
    emit zwischenstand(hinweise.isEmpty() ? QStringLiteral("Fetching heights from OpenTopoData…")
                                          : hinweise.join(QStringLiteral(" · ")));
    m_abruf.hole(m_weg);
}

// Wie HoehenprofilFenster::rechnen.
void HoehenprofilAbfrage::rechnenMit(const QVector<double>& hoehen)
{
    const int n = hoehen.size();
    if (n < 2 || n != m_weg.punkte) {
        emit fehlschlag(QStringLiteral("Couldn't fetch the terrain heights."));
        return;
    }
    const double D = Hoehenprofil::grosskreisKm(m_a.lat, m_a.lon, m_b.lat, m_b.lon);
    Fertig f;
    f.ein.distKm.resize(n);
    for (int i = 0; i < n; ++i) { f.ein.distKm[i] = D * i / (n - 1); }
    f.ein.gelaendeM = hoehen;
    if (m_a.gipfel && m_a.g.altM > 0) { f.ein.gelaendeM[0] = m_a.g.altM; }
    if (m_b.gipfel && m_b.g.altM > 0) { f.ein.gelaendeM[n - 1] = m_b.g.altM; }
    f.ein.antenneA = m_antA;
    f.ein.antenneB = m_antB;
    f.ein.freqMHz = Hoehenprofil::profilFrequenzMHz(m_entry.band, m_entry.freqMHz);
    f.ein.unsicherAKm = m_a.gipfel ? 0.0 : Hoehenprofil::locatorUnsicherheitKm(m_a.locator);
    f.ein.unsicherBKm = m_b.gipfel ? 0.0 : Hoehenprofil::locatorUnsicherheitKm(m_b.locator);
    f.erg = Hoehenprofil::rechne(f.ein);

    const QString call = m_entry.call.trimmed().toUpper();
    QStringList titel;
    titel << call + QStringLiteral("  ") + (m_b.gipfel ? m_b.g.ref : m_b.locator);
    titel << QStringLiteral("%1 km").arg(D, 0, 'f', 0);
    const QString mode = m_entry.mode.trimmed().toUpper();
    if (!mode.isEmpty()) { titel << mode; }
    if (m_entry.timeOn.isValid()) { titel << m_entry.timeOn.toUTC().date().toString(Qt::ISODate); }
    f.titel = titel.join(QStringLiteral("   ·   "));
    const auto hoehe = [](double v) {
        return std::isfinite(v) ? QString::number(v, 'f', 0) : QStringLiteral("?");
    };
    f.linksUnten = QStringLiteral("%1  %2 m").arg(endeName(m_a), hoehe(f.ein.gelaendeM.first()));
    f.rechtsUnten = QStringLiteral("%1  %2 m").arg(endeName(m_b), hoehe(f.ein.gelaendeM.last()));
    f.genauigkeit = m_b.gipfel ? QString() : Hoehenprofil::locatorGenauigkeit(m_b.locator);
    f.kurz = Hoehenprofil::urteilKurz(f.erg.urteil);
    f.text = Hoehenprofil::urteilText(f.erg, f.genauigkeit);
    f.quelle = m_quelle;
    f.gipfelA = m_a.gipfel;
    emit fertig(f);
}

} // namespace Longpath
