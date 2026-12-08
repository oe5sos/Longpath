// =================================================================
// src/core/Bakenmessung.cpp  (Longpath)
// =================================================================
//
// Longpath-original. Verfahren und Begruendung: Bakenmessung.h.
//
// =================================================================
// Modification history (Longpath):
//   2026-12-08 — Original fuer Longpath von Martin Fischer (OE5SOS),
//                 KI-gestuetzt ueber Anthropic Claude.
//   2026-12-08 — Strenger: Tonlage, Zeit, Pausenpegel, Rufzeichen allein.
//                 Martin Fischer (OE5SOS), KI-gestuetzt ueber Anthropic
//                 Claude.
//   2026-12-08 — Rohwerte fuers Protokoll.  Martin Fischer (OE5SOS),
//                 KI-gestuetzt ueber Anthropic Claude.
// =================================================================

#include "core/Bakenmessung.h"

#include <QVector>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

namespace Longpath::Bakenmessung {

namespace {

constexpr int    kTeiler      = 8;                 // 48 kHz -> 6 kHz
constexpr int    kRate6       = kRate / kTeiler;
constexpr int    kTaps        = 121;
constexpr double kGrenzHz     = 2600.0;
constexpr int    kFensterMs   = 100;
constexpr int    kSchrittMs   = 20;
constexpr int    kFenster     = kRate6 * kFensterMs / 1000;
constexpr int    kSchritt     = kRate6 * kSchrittMs / 1000;
constexpr double kBinHz       = 5.0;
/// Soweit um den erwarteten Ton wird das Rauschen mitgemessen.
constexpr double kRauschHz    = 300.0;
/// Rauschbandbreite des Hann-Fensters: 1,5 / 100 ms.
constexpr double kEnbwHz      = 15.0;
constexpr double kBezugHz     = 500.0;
/// So frueh oder spaet darf eine Aussendung ankommen (Laufzeit des
/// Tonwegs, Fehler der Rechneruhr).
constexpr int    kVersatzVonMs = -200;
constexpr int    kVersatzBisMs = 1200;
/// Unter dieser mittleren Leistung gilt der Ton als nicht vorhanden.
constexpr double kStille      = 1.0e-14;
/// In den Pausen der Bake muss es ruhig sein: hoechstens Rauschen plus
/// diesen Anteil der Tastung (mindestens plus einmal Rauschen).  Sonst ist
/// es ein stehender Pfeifton oder eine Aussendung zur falschen Zeit.
constexpr float  kRuheAnteil  = 0.15f;
constexpr float  kRuheMin     = 1.0f;
/// Liegt im Umkreis von +/-50 Hz etwas, das im Mittel des Slots mehr als
/// 20 dB staerker ist als die gefundene Tastung, dann ist das Gefundene
/// nur dessen Tastklicken.
constexpr int    kNachbarBins    = 10;
/// Halbe Breite der Hauptkeule des 100-ms-Fensters in Bins (+/-20 Hz).
constexpr int    kSpitzeBins     = 4;
constexpr float  kSplitterFaktor = 100.0f;

// Tiefpass (Sinc mit Hamming-Fenster) und gleich auf 6 kHz herunter,
// mittig gelegt, also ohne Verzoegerung.
std::vector<float> herunter(const float* ton, int anzahl)
{
    std::array<float, kTaps> h{};
    const double fg = kGrenzHz / kRate;
    double summe = 0.0;
    for (int i = 0; i < kTaps; ++i) {
        const int k = i - (kTaps - 1) / 2;
        const double sinc = k == 0
            ? 2.0 * fg
            : std::sin(2.0 * std::numbers::pi * fg * k) / (std::numbers::pi * k);
        const double w = 0.54 - 0.46 * std::cos(2.0 * std::numbers::pi * i
                                                / (kTaps - 1));
        h[static_cast<size_t>(i)] = static_cast<float>(sinc * w);
        summe += sinc * w;
    }
    for (float& v : h) { v = static_cast<float>(v / summe); }

    const int n = anzahl / kTeiler;
    std::vector<float> aus(static_cast<size_t>(std::max(0, n)), 0.0f);
    const int halb = (kTaps - 1) / 2;
    for (int m = 0; m < n; ++m) {
        const int mitte = m * kTeiler;
        const int von = std::max(0, mitte - halb);
        const int bis = std::min(anzahl - 1, mitte + halb);
        float s = 0.0f;
        for (int i = von; i <= bis; ++i) {
            const float x = ton[i];
            if (!std::isfinite(x)) { continue; }
            s += x * h[static_cast<size_t>(i - mitte + halb)];
        }
        aus[static_cast<size_t>(m)] = s;
    }
    return aus;
}

float db500(float ueberRauschen)
{
    return static_cast<float>(
        10.0 * std::log10(std::max(ueberRauschen, 1.0e-3f))
        - 10.0 * std::log10(kBezugHz / kEnbwHz));
}

} // namespace

Ergebnis messe(const float* ton, int anzahl, const Auftrag& auftrag)
{
    Ergebnis ergebnis;
    if (ton == nullptr || anzahl <= 0 || auftrag.call.isEmpty()) {
        ergebnis.ohneDaten = "kein Ton";
        return ergebnis;
    }
    ergebnis.proben = anzahl;
    float spitze = 0.0f;
    for (int i = 0; i < anzahl; ++i) {
        const float betrag = std::abs(ton[i]);
        if (betrag == 0.0f) { ++ergebnis.nullProben; }
        if (std::isfinite(betrag)) { spitze = std::max(spitze, betrag); }
    }
    ergebnis.spitzeDbfs = 20.0f * std::log10(std::max(spitze, 1.0e-10f));

    const std::array<Bakenplan::Taste, Bakenplan::kStriche> striche =
        Bakenplan::striche(auftrag.call);
    // Ohne den vierten Strich samt etwas Stille dahinter ist es keine
    // Messung.
    const int noetigMs = striche.back().bisMs + 300;
    if (anzahl < static_cast<int>(static_cast<qint64>(noetigMs) * kRate / 1000)) {
        ergebnis.ohneDaten = "zu wenig Ton";
        return ergebnis;
    }

    const std::vector<float> x = herunter(ton, anzahl);
    const int n = static_cast<int>(x.size());
    if (n < kFenster) { ergebnis.ohneDaten = "zu wenig Ton"; return ergebnis; }
    double leistung = 0.0;
    for (const float v : x) { leistung += static_cast<double>(v) * v; }
    if (leistung / n < kStille) { ergebnis.ohneDaten = "Ton ist still"; return ergebnis; }

    // ── Bins und Fenster ────────────────────────────────────────────
    const double untenHz =
        std::ceil(std::max(100.0, auftrag.tonHz - kRauschHz) / kBinHz) * kBinHz;
    const double obenHz = std::min(2800.0, auftrag.tonHz + kRauschHz);
    const int bins = static_cast<int>((obenHz - untenHz) / kBinHz) + 1;
    if (bins < 20) { ergebnis.ohneDaten = "Tonlage ausserhalb"; return ergebnis; }
    const int fenster = (n - kFenster) / kSchritt + 1;

    std::array<float, kFenster> hann{};
    for (int i = 0; i < kFenster; ++i) {
        hann[static_cast<size_t>(i)] = static_cast<float>(
            0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * (i + 0.5) / kFenster));
    }

    // r[t * bins + b] = Leistung im Verhaeltnis zum Rauschen.
    std::vector<float> r(static_cast<size_t>(fenster) * bins, 1.0f);
    std::vector<char> gueltig(static_cast<size_t>(fenster), 0);
    std::vector<float> p(static_cast<size_t>(bins));
    std::vector<float> sortiert(static_cast<size_t>(bins));
    std::vector<float> koeff(static_cast<size_t>(bins));
    for (int b = 0; b < bins; ++b) {
        koeff[static_cast<size_t>(b)] = static_cast<float>(
            2.0 * std::cos(2.0 * std::numbers::pi * (untenHz + b * kBinHz)
                           / kRate6));
    }
    std::array<float, kFenster> stueck{};
    int ungueltig = 0;
    std::vector<float> rauschJeFenster;
    rauschJeFenster.reserve(static_cast<size_t>(fenster));
    for (int t = 0; t < fenster; ++t) {
        for (int i = 0; i < kFenster; ++i) {
            stueck[static_cast<size_t>(i)] =
                x[static_cast<size_t>(t * kSchritt + i)] * hann[static_cast<size_t>(i)];
        }
        for (int b = 0; b < bins; ++b) {
            const float c = koeff[static_cast<size_t>(b)];
            float s1 = 0.0f;
            float s2 = 0.0f;
            for (const float v : stueck) {
                const float s = v + c * s1 - s2;
                s2 = s1;
                s1 = s;
            }
            p[static_cast<size_t>(b)] = s1 * s1 + s2 * s2 - c * s1 * s2;
        }
        sortiert = p;
        const auto mitte = sortiert.begin() + bins / 2;
        std::nth_element(sortiert.begin(), mitte, sortiert.end());
        // Median einer Rauschleistung = ln 2 mal ihr Mittel.
        const float rauschen = *mitte / static_cast<float>(std::numbers::ln2);
        if (!(rauschen > 0.0f)) { ++ungueltig; continue; }
        rauschJeFenster.push_back(rauschen);
        gueltig[static_cast<size_t>(t)] = 1;
        for (int b = 0; b < bins; ++b) {
            r[static_cast<size_t>(t) * bins + b] = p[static_cast<size_t>(b)] / rauschen;
        }
    }
    // Nur fuers Protokoll: Rauschboden in 500 Hz.  Weisses Rauschen der
    // Varianz s^2 gibt je Bin s^2 mal die Fensterenergie, und in 500 Hz
    // liegt davon s^2 * 500 / (kRate6 / 2).
    if (!rauschJeFenster.empty()) {
        double energie = 0.0;
        for (const float v : hann) { energie += static_cast<double>(v) * v; }
        const auto mitte = rauschJeFenster.begin()
                           + static_cast<std::ptrdiff_t>(rauschJeFenster.size() / 2);
        std::nth_element(rauschJeFenster.begin(), mitte, rauschJeFenster.end());
        ergebnis.rauschenDbfs = static_cast<float>(10.0 * std::log10(
            *mitte / energie * kBezugHz / (kRate6 / 2.0)));
    }
    // Luecken im Ton (stumm geschaltet, Strom weg): lieber nichts sagen.
    if (ungueltig * 5 > fenster) { ergebnis.ohneDaten = "Luecken im Ton"; return ergebnis; }

    // Je Bin der staerkste Nachbar im Mittel des ganzen Slots.
    std::vector<float> nachbar(static_cast<size_t>(bins), 0.0f);
    {
        std::vector<double> mittel(static_cast<size_t>(bins), 0.0);
        for (int t = 0; t < fenster; ++t) {
            if (!gueltig[static_cast<size_t>(t)]) { continue; }
            for (int b = 0; b < bins; ++b) {
                mittel[static_cast<size_t>(b)] += r[static_cast<size_t>(t) * bins + b];
            }
        }
        for (int b = 0; b < bins; ++b) {
            const int von = std::max(0, b - kNachbarBins);
            const int bis = std::min(bins - 1, b + kNachbarBins);
            nachbar[static_cast<size_t>(b)] = static_cast<float>(
                *std::max_element(mittel.begin() + von, mittel.begin() + bis + 1)
                / std::max(1, fenster - ungueltig));
        }
    }

    // ── Die Schablone ───────────────────────────────────────────────
    // gewichtBis[ms] = Anteil des Fensters bis ms; die Leistung eines
    // teilweise getasteten Fensters geht mit dem Quadrat.
    std::array<float, kFensterMs + 1> gewichtBis{};
    float summe = 0.0f;
    for (const float v : hann) { summe += v; }
    float laufend = 0.0f;
    int i = 0;
    for (int ms = 0; ms <= kFensterMs; ++ms) {
        const int bis = ms * kRate6 / 1000;
        while (i < bis) { laufend += hann[static_cast<size_t>(i++)]; }
        gewichtBis[static_cast<size_t>(ms)] = laufend / summe;
    }

    QVector<Bakenplan::Taste> hundertWatt =
        Bakenplan::rufzeichenElemente(auftrag.call);
    hundertWatt.append(striche.front());

    const int sucheVon = std::max(
        0, static_cast<int>(std::ceil((auftrag.tonHz - auftrag.suchHz - untenHz) / kBinHz)));
    const int sucheBis = std::min(
        bins - 1, static_cast<int>(std::floor((auftrag.tonHz + auftrag.suchHz - untenHz) / kBinHz)));

    float besteGuete = 0.0f;
    float besterRuf = 0.0f;
    float besterGrund = 1.0f;
    int besterBin = -1;
    int besterVersatz = 0;
    bool gerechnet = false;
    std::vector<float> w(static_cast<size_t>(fenster));
    std::vector<int> bereich;
    bereich.reserve(static_cast<size_t>(fenster));
    std::vector<float> summeWr(static_cast<size_t>(bins));
    std::vector<float> summeR(static_cast<size_t>(bins));
    // Die Pausen der Bake, jede fuer sich: zwischen den Zeichen des
    // Rufzeichens, die Wortpause vor dem ersten Strich, nach dem vierten.
    std::vector<float> pauseVorne(static_cast<size_t>(bins));
    std::vector<float> pauseWort(static_cast<size_t>(bins));
    std::vector<float> pauseHinten(static_cast<size_t>(bins));
    std::vector<float> steigungen(static_cast<size_t>(bins), 0.0f);
    const int rufEndeMs = hundertWatt.at(hundertWatt.size() - 2).bisMs;

    for (int versatz = kVersatzVonMs; versatz <= kVersatzBisMs; versatz += kSchrittMs) {
        bereich.clear();
        const int vorneBis = striche.front().bisMs + 150 + versatz;
        const int hintenVon = striche.back().bisMs + 100 + versatz;
        const int hintenBis = Bakenplan::kSlotMs + versatz;
        for (int t = 0; t < fenster; ++t) {
            if (!gueltig[static_cast<size_t>(t)]) { continue; }
            const int von = t * kSchrittMs;
            const int bis = von + kFensterMs;
            const bool vorne = bis <= vorneBis;
            const bool hinten = von >= hintenVon && bis <= hintenBis;
            if (!vorne && !hinten) { continue; }
            float anteil = 0.0f;
            for (const Bakenplan::Taste& taste : std::as_const(hundertWatt)) {
                const int a = std::clamp(taste.vonMs + versatz - von, 0, kFensterMs);
                const int e = std::clamp(taste.bisMs + versatz - von, 0, kFensterMs);
                if (e > a) {
                    anteil += gewichtBis[static_cast<size_t>(e)]
                              - gewichtBis[static_cast<size_t>(a)];
                }
            }
            w[static_cast<size_t>(t)] = anteil * anteil;
            bereich.push_back(t);
        }
        const int anz = static_cast<int>(bereich.size());
        if (anz < 100) { continue; }

        double sw = 0.0;
        double sww = 0.0;
        std::fill(summeWr.begin(), summeWr.end(), 0.0f);
        std::fill(summeR.begin(), summeR.end(), 0.0f);
        std::fill(pauseVorne.begin(), pauseVorne.end(), 0.0f);
        std::fill(pauseWort.begin(), pauseWort.end(), 0.0f);
        std::fill(pauseHinten.begin(), pauseHinten.end(), 0.0f);
        int anzVorne = 0;
        int anzWort = 0;
        int anzHinten = 0;
        for (const int t : bereich) {
            const float wt = w[static_cast<size_t>(t)];
            sw += wt;
            sww += static_cast<double>(wt) * wt;
            const float* zeile = &r[static_cast<size_t>(t) * bins];
            for (int b = sucheVon; b <= sucheBis; ++b) {
                summeWr[static_cast<size_t>(b)] += wt * zeile[b];
                summeR[static_cast<size_t>(b)] += zeile[b];
            }
            if (wt > 0.0f) { continue; }
            const int von = t * kSchrittMs;
            const bool hinten = von >= hintenVon;
            const bool wort = !hinten && von >= rufEndeMs + versatz
                              && von + kFensterMs <= striche.front().vonMs + versatz;
            std::vector<float>& pause =
                hinten ? pauseHinten : (wort ? pauseWort : pauseVorne);
            ++(hinten ? anzHinten : (wort ? anzWort : anzVorne));
            for (int b = sucheVon; b <= sucheBis; ++b) {
                pause[static_cast<size_t>(b)] += zeile[b];
            }
        }
        const double nenner = sww - sw * sw / anz;
        if (nenner < 1.0 || anzVorne == 0 || anzWort == 0 || anzHinten == 0) {
            continue;
        }
        gerechnet = true;
        for (int b = sucheVon; b <= sucheBis; ++b) {
            steigungen[static_cast<size_t>(b)] = static_cast<float>(
                (summeWr[static_cast<size_t>(b)] - sw * summeR[static_cast<size_t>(b)] / anz)
                / nenner);
        }
        const bool zurZeit = versatz >= kTreffVonMs && versatz <= kTreffBisMs;
        for (int b = sucheVon; b <= sucheBis; ++b) {
            const float steigung = steigungen[static_cast<size_t>(b)];
            const double hz = untenHz + b * kBinHz;
            const bool trifft = zurZeit && std::abs(hz - auftrag.tonHz) <= kTreffHz;
            // Der Wert ist hoechstens die Steigung (der Pausenpegel ist
            // mindestens eins): was die nicht schlaegt, scheidet aus.
            float& bisher = trifft ? besteGuete : ergebnis.fremdGuete;
            if (steigung <= bisher) { continue; }
            // Geprueft wird nur die Spitze selbst.  Faellt sie durch,
            // darf nicht ihre schwaechere Flanke 10 Hz daneben gewinnen.
            const auto von = steigungen.begin() + std::max(sucheVon, b - kSpitzeBins);
            const auto bis = steigungen.begin() + std::min(sucheBis, b + kSpitzeBins) + 1;
            if (steigung < *std::max_element(von, bis)) { continue; }
            const float vorne = pauseVorne[static_cast<size_t>(b)] / anzVorne;
            const float wort = pauseWort[static_cast<size_t>(b)] / anzWort;
            const float hinten = pauseHinten[static_cast<size_t>(b)] / anzHinten;
            const float erlaubt = 1.0f + std::max(kRuheMin, kRuheAnteil * steigung);
            if (vorne > erlaubt || wort > erlaubt || hinten > erlaubt) { continue; }
            if (nachbar[static_cast<size_t>(b)] > kSplitterFaktor * (steigung + 1.0f)) {
                continue;
            }
            const float pausenPegel = std::max(1.0f,
                (pauseVorne[static_cast<size_t>(b)] + pauseWort[static_cast<size_t>(b)]
                 + pauseHinten[static_cast<size_t>(b)])
                    / static_cast<float>(anzVorne + anzWort + anzHinten));
            const float wert = steigung / pausenPegel;
            if (wert <= bisher) { continue; }
            bisher = wert;
            if (!trifft) {
                ergebnis.fremdTonHz = hz;
                ergebnis.fremdVersatzMs = versatz;
                continue;
            }
            // Das Rufzeichen fuer sich: dieselbe Rechnung, nur bis zum
            // ersten Strich.
            const int strichAb = striche.front().vonMs + versatz;
            double rw = 0.0;
            double rww = 0.0;
            double rwr = 0.0;
            double rr = 0.0;
            int rn = 0;
            for (const int t : bereich) {
                if (t * kSchrittMs + kFensterMs > strichAb) { continue; }
                const float wt = w[static_cast<size_t>(t)];
                const float rt = r[static_cast<size_t>(t) * bins + b];
                rw += wt;
                rww += static_cast<double>(wt) * wt;
                rwr += static_cast<double>(wt) * rt;
                rr += rt;
                ++rn;
            }
            const double rnenner = rn > 0 ? rww - rw * rw / rn : 0.0;
            besterRuf = rnenner > 0.0
                ? static_cast<float>((rwr - rw * rr / rn) / rnenner) / pausenPegel
                : 0.0f;
            besterGrund = std::max(1.0f, hinten);
            besterBin = b;
            besterVersatz = versatz;
        }
    }
    if (!gerechnet) { ergebnis.ohneDaten = "zu wenig brauchbare Fenster"; return ergebnis; }

    ergebnis.befund = Befund::Nichts;
    // Ein Treffer ausserhalb zaehlt nur als Auskunft, und nur wenn er
    // sonst gewonnen haette.
    if (ergebnis.fremdGuete < std::max(kSchwelleSchablone, besteGuete)) {
        ergebnis.fremdGuete = 0.0f;
    }
    if (besterBin < 0) {
        ergebnis.abgelehnt = Ablehnung::KeinTreffer;
        return ergebnis;
    }
    ergebnis.guete = besteGuete;
    ergebnis.ruf = besterRuf;
    ergebnis.rufNoetig = std::max(kSchwelleRuf, kRufAnteil * besteGuete);
    ergebnis.tonHz = untenHz + besterBin * kBinHz;
    ergebnis.versatzMs = besterVersatz;
    if (besteGuete < kSchwelleSchablone) {
        ergebnis.abgelehnt = Ablehnung::GueteZuKlein;
        return ergebnis;
    }
    if (besterRuf < ergebnis.rufNoetig) {
        ergebnis.abgelehnt = Ablehnung::OhneRufzeichen;
        return ergebnis;
    }

    // ── Die vier Striche ────────────────────────────────────────────
    for (int k = 0; k < Bakenplan::kStriche; ++k) {
        const Bakenplan::Taste& taste = striche[static_cast<size_t>(k)];
        double s = 0.0;
        int anz = 0;
        for (int t = 0; t < fenster; ++t) {
            if (!gueltig[static_cast<size_t>(t)]) { continue; }
            const int von = t * kSchrittMs;
            if (von < taste.vonMs + besterVersatz
                || von + kFensterMs > taste.bisMs + besterVersatz) {
                continue;
            }
            s += r[static_cast<size_t>(t) * bins + besterBin];
            ++anz;
        }
        if (anz < 20) { break; }
        const float ueber = static_cast<float>(s / anz) - besterGrund;
        if (ueber < kSchwelleStrich * besterGrund) { break; }
        ergebnis.strichDb[static_cast<size_t>(k)] = db500(ueber);
        ergebnis.striche = k + 1;
    }
    if (ergebnis.striche > 0) {
        ergebnis.befund = Befund::Gehoert;
        ergebnis.snrDb = ergebnis.strichDb[0];
    } else {
        ergebnis.abgelehnt = Ablehnung::StrichZuSchwach;
    }
    return ergebnis;
}

} // namespace Longpath::Bakenmessung
