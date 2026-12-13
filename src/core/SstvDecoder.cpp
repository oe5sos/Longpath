// SPDX-License-Identifier: GPL-3.0-or-later
//
// Longpath - SstvDecoder. Siehe SstvDecoder.h.

#include "core/SstvDecoder.h"

#include <algorithm>
#include <cmath>

namespace Longpath {
namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr int    kRate   = SstvDecoder::kSampleRate;
constexpr double kMs     = kRate / 1000.0;            // Proben je Millisekunde
constexpr int    kTaps   = 41;
constexpr double kLoHz   = 1700.0;
constexpr int    kBlock  = 12;                        // 1 ms
constexpr int    kKlasseL = 0, kKlasseB = 1, kKlasseO = 2;

int klasseVon(double m)
{
    if (std::abs(m - 1900.0) <= 100.0) { return kKlasseL; }
    if (m >= 1050.0 && m <= 1350.0)    { return kKlasseB; }
    return kKlasseO;
}

// Zeiten je Betriebsart (ms). Siehe die Kopfzeile in SstvDecoder.h.
constexpr double kMartinSync = 4.862, kMartinPause = 0.572;
constexpr double kScottieSep = 1.5,  kScottieSync = 9.0;
constexpr double kRobotSync  = 9.0,  kRobotPorch = 3.0, kRobotSep = 4.5, kRobotSepPorch = 1.5;
constexpr double kPdSync     = 20.0, kPdPorch = 2.08;

double wert(double mittelHz)
{
    return std::clamp((mittelHz - 1500.0) / 800.0, 0.0, 1.0);
}

int clamp255(double v) { return int(std::clamp(v, 0.0, 255.0) + 0.5); }

QRgb ausYuv(double y, double ry, double by)
{
    // y, ry, by in 0..1; Farbdifferenzen um 0,5.
    const double Y = 255.0 * y, Cr = 255.0 * ry - 128.0, Cb = 255.0 * by - 128.0;
    return qRgb(clamp255(Y + 1.402 * Cr),
                clamp255(Y - 0.344 * Cb - 0.714 * Cr),
                clamp255(Y + 1.772 * Cb));
}

} // namespace

const QVector<SstvMode>& SstvDecoder::modes()
{
    using F = SstvMode::Family;
    static const QVector<SstvMode> m = []() {
        QVector<SstvMode> v;
        auto martin = [&](int vis, const char* n, double scan) {
            v.append({vis, QString::fromLatin1(n), F::Martin, 320, 256, scan,
                      kMartinSync + 4 * kMartinPause + 3 * scan});
        };
        martin(44, "Martin M1", 146.432);
        martin(40, "Martin M2", 73.216);
        auto scottie = [&](int vis, const char* n, double scan) {
            v.append({vis, QString::fromLatin1(n), F::Scottie, 320, 256, scan,
                      3 * scan + 2 * kScottieSep + kScottieSync + kScottieSep});
        };
        scottie(60, "Scottie S1", 138.24);
        scottie(56, "Scottie S2", 88.064);
        scottie(76, "Scottie DX", 345.6);
        v.append({8,  QStringLiteral("Robot 36"), F::Robot36, 320, 240, 88.0, 150.0});
        v.append({12, QStringLiteral("Robot 72"), F::Robot72, 320, 240, 138.0, 300.0});
        auto pd = [&](int vis, const char* n, int w, int h, double scan) {
            v.append({vis, QString::fromLatin1(n), F::Pd, w, h, scan,
                      kPdSync + kPdPorch + 4 * scan});
        };
        pd(93, "PD50", 320, 256, 91.52);
        pd(99, "PD90", 320, 256, 170.24);
        pd(95, "PD120", 640, 496, 121.6);
        pd(96, "PD180", 640, 496, 183.04);
        return v;
    }();
    return m;
}

const SstvMode* SstvDecoder::modeForVis(int vis)
{
    for (const SstvMode& m : modes()) { if (m.vis == vis) { return &m; } }
    return nullptr;
}

SstvDecoder::SstvDecoder(QObject* parent)
    : QObject(parent)
{
    m_taps.resize(kTaps);
    const int mitte = kTaps / 2;
    const double fc = 1100.0 / kRate;
    double summe = 0.0;
    for (int n = 0; n < kTaps; ++n) {
        const double x = n - mitte;
        const double s = (x == 0.0) ? 2.0 * fc : std::sin(2.0 * kPi * fc * x) / (kPi * x);
        m_taps[n] = s * (0.54 - 0.46 * std::cos(2.0 * kPi * n / (kTaps - 1)));
        summe += m_taps[n];
    }
    for (double& t : m_taps) { t /= summe; }
    reset();
}

void SstvDecoder::reset()
{
    m_verlauf.assign(kTaps, std::complex<double>(0.0, 0.0));
    m_verlaufPos = 0;
    m_loPhase = 0.0;
    m_vorher = {1.0, 0.0};
    m_f.clear();
    m_base = 0;
    m_naechster = 0;
    m_blockNr = 0;
    m_naechsterBlock = 0;
    m_laeufe.clear();
    m_aktKlasse = -1;
    m_ausreisser = 0;
    m_wartKlasse = -1;
    m_zustand = Zustand::Suche;
    m_modus = nullptr;
    m_zeile = 0;
    m_ohneSync = 0;
}

double SstvDecoder::f(qint64 abs) const
{
    const qint64 i = abs - m_base;
    if (i < 0 || i >= m_f.size()) { return 1700.0; }
    return m_f[int(i)];
}

double SstvDecoder::mitteleUeber(double von, double bis) const
{
    qint64 a = qint64(std::ceil(von)), b = qint64(std::floor(bis));
    if (b < a) { a = b = qint64(std::llround((von + bis) / 2.0)); }
    double s = 0.0;
    int n = 0;
    for (qint64 i = a; i <= b; ++i) { s += f(i); ++n; }
    return n ? s / n : 1700.0;
}

void SstvDecoder::feed(const float* proben, int n)
{
    if (!proben) { return; }
    for (int k = 0; k < n; ++k) {
        m_loPhase += 2.0 * kPi * kLoHz / kRate;
        if (m_loPhase > 2.0 * kPi) { m_loPhase -= 2.0 * kPi; }
        const double x = proben[k];
        m_verlauf[m_verlaufPos] = std::complex<double>(x * std::cos(m_loPhase),
                                                       -x * std::sin(m_loPhase));
        m_verlaufPos = (m_verlaufPos + 1) % kTaps;
        std::complex<double> z{0.0, 0.0};
        int idx = m_verlaufPos;
        for (int t = 0; t < kTaps; ++t) {
            z += m_verlauf[idx] * m_taps[t];
            if (++idx == kTaps) { idx = 0; }
        }
        const std::complex<double> d = z * std::conj(m_vorher);
        m_vorher = z;
        double hz = kLoHz;
        if (std::abs(d) > 1e-12) {
            hz = kLoHz + std::atan2(d.imag(), d.real()) * kRate / (2.0 * kPi);
        }
        m_f.append(float(hz));
        ++m_naechster;
    }
    verarbeiteBloecke();
}

void SstvDecoder::trimme()
{
    if (m_zustand == Zustand::Bild) { return; }
    constexpr int kMax = 60000, kBehalten = 40000;
    if (m_f.size() > kMax) {
        const int ab = m_f.size() - kBehalten;
        m_f.remove(0, ab);
        m_base += ab;
    }
}

void SstvDecoder::verarbeiteBloecke()
{
    if (m_zustand == Zustand::Suche) {
        while ((m_naechsterBlock + 1) * kBlock <= m_naechster) {
            const double m = mitteleUeber(double(m_naechsterBlock * kBlock),
                                          double((m_naechsterBlock + 1) * kBlock - 1));
            blockKlasse(m, m_naechsterBlock);
            ++m_naechsterBlock;
            if (m_zustand != Zustand::Suche) { break; }
        }
    }
    if (m_zustand == Zustand::VisWarten) {
        if (m_naechster >= m_visStart + qint64(310.0 * kMs)) { liesVis(); }
    }
    if (m_zustand == Zustand::Bild) {
        while (zeileAbarbeiten()) {}
    }
    trimme();
}

void SstvDecoder::blockKlasse(double mittel, qint64 blockNr)
{
    const int c = klasseVon(mittel);
    if (m_aktKlasse < 0) {
        m_laeufe.clear();
        m_laeufe.append({c, blockNr, 1});
        m_aktKlasse = c;
        return;
    }
    Lauf& akt = m_laeufe.last();
    if (c == m_aktKlasse) {
        akt.laenge = blockNr - akt.start + 1;
        m_wartKlasse = -1;
    } else {
        if (m_wartKlasse == c) {
            // Zweiter Block der neuen Klasse hintereinander: Wechsel.
            const qint64 wechsel = m_wartStart;
            akt.laenge = wechsel - akt.start;
            // Kurze „Sonstige"-Laeufe sind Uebergaenge, keine Abschnitte.
            if (akt.klasse == kKlasseO && akt.laenge < 5 && m_laeufe.size() > 1) {
                m_laeufe.removeLast();
            }
            m_laeufe.append({c, wechsel, blockNr - wechsel + 1});
            m_aktKlasse = c;
            m_wartKlasse = -1;
            while (m_laeufe.size() > 6) { m_laeufe.removeFirst(); }
        } else {
            m_wartKlasse = c;
            m_wartStart = blockNr;
            // Nur hier: im Zweig davor wurde m_laeufe veraendert
            // (append/removeLast/removeFirst), `akt` zeigte danach ins
            // Leere -- ein Schreiben darueber war ein Heap-Fehler, den
            // der Speicherpruefer am 2026-12-13 fand (tst_sstv stuerzte
            // in jedem dritten Lauf spaeter in einer fremden Stelle ab).
            akt.laenge = std::max<qint64>(akt.laenge, blockNr - akt.start);
        }
    }
    pruefeVisMuster();
}

// [Leitton >=150 ms][Pause 1200 4..20 ms][Leitton >=150 ms][1200 >=20 ms]
void SstvDecoder::pruefeVisMuster()
{
    const int n = m_laeufe.size();
    if (n < 4) { return; }
    const Lauf& d = m_laeufe[n - 1];
    const Lauf& c = m_laeufe[n - 2];
    const Lauf& b = m_laeufe[n - 3];
    const Lauf& a = m_laeufe[n - 4];
    if (d.klasse != kKlasseB || d.laenge < 20) { return; }
    if (c.klasse != kKlasseL || c.laenge < 150) { return; }
    if (b.klasse != kKlasseB || b.laenge < 4 || b.laenge > 20) { return; }
    if (a.klasse != kKlasseL || a.laenge < 150) { return; }
    m_visStart = d.start * kBlock;
    m_zustand = Zustand::VisWarten;
    m_laeufe.clear();
    m_aktKlasse = -1;
}

void SstvDecoder::liesVis()
{
    int vis = 0, ones = 0;
    for (int k = 0; k < 8; ++k) {
        const double mitte = double(m_visStart) + (30.0 * (k + 1) + 15.0) * kMs;
        const double m = mitteleUeber(mitte - 8.0 * kMs, mitte + 8.0 * kMs);
        const int bit = (m < 1200.0) ? 1 : 0;
        if (k < 7) { vis |= bit << k; }
        ones += bit;
    }
    const SstvMode* mode = (ones % 2 == 0) ? modeForVis(vis) : nullptr;
    if (!mode) {
        // Kein bekannter Kopf: weitersuchen, nach hinten bis hinter das Gelesene.
        m_zustand = Zustand::Suche;
        m_naechsterBlock = (m_visStart + qint64(300.0 * kMs)) / kBlock;
        return;
    }
    m_modus = mode;
    m_bild = QImage(mode->width, mode->height, QImage::Format_RGB32);
    m_bild.fill(Qt::black);
    m_zeile = 0;
    m_ohneSync = 0;
    double start = double(m_visStart) + 300.0 * kMs;
    if (mode->family == SstvMode::Family::Scottie) { start += kScottieSync * kMs; }
    m_zeilenStart = start;
    m_zustand = Zustand::Bild;
    emit modeDetected(mode->name, mode->width, mode->height);
}

// Suche den Synchronimpuls (unter 1350 Hz) um `erwartet`; Anfang des
// naechstliegenden ausreichend langen Laufs, sonst NAN.
double SstvDecoder::suchSync(double erwartet, double fenster, double syncDauer, bool vomEnde) const
{
    const qint64 lo = qint64(erwartet - fenster), hi = qint64(erwartet + fenster);
    const int glatt = 6;
    const double minLaenge = 0.5 * syncDauer * kMs;
    double best = NAN, bestAbstand = 1e18;
    qint64 laufStart = -1;
    for (qint64 i = lo; i <= hi + int(syncDauer * kMs); ++i) {
        double s = 0.0;
        for (int k = 0; k < glatt; ++k) { s += f(i + k); }
        const bool unten = (s / glatt) < 1350.0;
        if (unten && laufStart < 0) { laufStart = i; }
        if ((!unten || i == hi + int(syncDauer * kMs)) && laufStart >= 0) {
            const double laenge = double(i - laufStart);
            if (laenge >= minLaenge && laufStart >= lo - 1 && laufStart <= hi) {
                const double ab = std::abs(double(laufStart) - erwartet);
                if (ab < bestAbstand) {
                    bestAbstand = ab;
                    // Das Stoppbit des VIS-Kopfes (1200 Hz) haengt an der
                    // ersten Synchronzeile: dort zaehlt das Ende des Laufs.
                    best = vomEnde ? double(i) - syncDauer * kMs : double(laufStart);
                }
            }
            laufStart = -1;
        }
    }
    return best;
}

void SstvDecoder::leseScan(double start, double dauer, int breite, QVector<float>& aus) const
{
    aus.resize(breite);
    const double proPunkt = dauer / breite;
    for (int x = 0; x < breite; ++x) {
        double a = start + x * proPunkt, b = a + proPunkt;
        if (proPunkt >= 4.0) {                      // die mittleren 70 %
            const double rand = 0.15 * proPunkt;
            a += rand; b -= rand;
        }
        aus[x] = float(wert(mitteleUeber(a, b)));
    }
}

bool SstvDecoder::zeileAbarbeiten()
{
    using Fam = SstvMode::Family;
    const SstvMode& m = *m_modus;
    const double lineSamples = m.lineMs * kMs;
    // Ist die ganze Zeile samt Ausreichung fuer die Synchronsuche da?
    if (double(m_naechster) < m_zeilenStart + lineSamples + 25.0 * kMs) { return false; }

    double syncOff = 0.0, syncDur = 0.0;
    switch (m.family) {
    case Fam::Martin:  syncOff = 0.0; syncDur = kMartinSync; break;
    case Fam::Scottie: syncOff = kScottieSep + m.scanMs + kScottieSep + m.scanMs;
                       syncDur = kScottieSync; break;
    case Fam::Robot36:
    case Fam::Robot72: syncOff = 0.0; syncDur = kRobotSync; break;
    case Fam::Pd:      syncOff = 0.0; syncDur = kPdSync; break;
    }
    const double fenster = (m_zeile == 0 ? 20.0 : 8.0) * kMs;     // Zeile 0: auch das Stoppbit
    const bool ersteSyncErst = (m_zeile == 0 && syncOff == 0.0);
    const double s = suchSync(m_zeilenStart + syncOff * kMs, fenster, syncDur,
                              ersteSyncErst);
    if (!std::isnan(s)) {
        m_zeilenStart = s - syncOff * kMs;
        m_ohneSync = 0;
    } else if (++m_ohneSync >= 25) {
        beende(false);
        return false;
    }

    const double L = m_zeilenStart;
    QVector<float>* p = m_puffer;
    const int W = m.width;
    auto setzeRgb = [&](int row, const QVector<float>& r, const QVector<float>& g,
                        const QVector<float>& b) {
        if (row >= m.height) { return; }
        QRgb* zeile = reinterpret_cast<QRgb*>(m_bild.scanLine(row));
        for (int x = 0; x < W; ++x) {
            zeile[x] = qRgb(clamp255(255.0 * r[x]), clamp255(255.0 * g[x]),
                            clamp255(255.0 * b[x]));
        }
    };
    int fertigeZeilen = 1;
    int ersteZeile = m_zeile;

    switch (m.family) {
    case Fam::Martin: {
        const double c0 = L + (kMartinSync + kMartinPause) * kMs;
        const double schritt = (m.scanMs + kMartinPause) * kMs;
        leseScan(c0, m.scanMs * kMs, W, p[0]);                 // G
        leseScan(c0 + schritt, m.scanMs * kMs, W, p[1]);       // B
        leseScan(c0 + 2 * schritt, m.scanMs * kMs, W, p[2]);   // R
        setzeRgb(m_zeile, p[2], p[0], p[1]);
        break;
    }
    case Fam::Scottie: {
        const double g0 = L + kScottieSep * kMs;
        const double b0 = g0 + (m.scanMs + kScottieSep) * kMs;
        const double r0 = L + (syncOff + kScottieSync + kScottieSep) * kMs;
        leseScan(g0, m.scanMs * kMs, W, p[0]);
        leseScan(b0, m.scanMs * kMs, W, p[1]);
        leseScan(r0, m.scanMs * kMs, W, p[2]);
        setzeRgb(m_zeile, p[2], p[0], p[1]);
        break;
    }
    case Fam::Robot36: {
        const double y0 = L + (kRobotSync + kRobotPorch) * kMs;
        const double c0 = y0 + (88.0 + kRobotSep + kRobotSepPorch) * kMs;
        leseScan(y0, 88.0 * kMs, W, p[0]);
        leseScan(c0, 44.0 * kMs, W, (m_zeile % 2 == 0) ? p[1] : p[2]);
        if (m_zeile % 2 == 1) {
            // Paar vollstaendig: beide Zeilen mit denselben Farbdifferenzen.
            // Die Helligkeit der geraden Zeile ist in p[3] abgelegt.
            for (int r = 0; r < 2; ++r) {
                const int row = m_zeile - 1 + r;
                if (row >= m.height) { continue; }
                const QVector<float>& y = (r == 0) ? p[3] : p[0];
                QRgb* zl = reinterpret_cast<QRgb*>(m_bild.scanLine(row));
                for (int x = 0; x < W; ++x) { zl[x] = ausYuv(y[x], p[1][x], p[2][x]); }
            }
            fertigeZeilen = 2;
            ersteZeile = m_zeile - 1;
        } else {
            p[3] = p[0];
            // Bis zur zweiten Zeile des Paars grau vorzeigen.
            QRgb* zl = reinterpret_cast<QRgb*>(m_bild.scanLine(m_zeile));
            for (int x = 0; x < W; ++x) { zl[x] = ausYuv(p[0][x], 0.5f, 0.5f); }
        }
        break;
    }
    case Fam::Robot72: {
        const double y0 = L + (kRobotSync + kRobotPorch) * kMs;
        const double v0 = y0 + (138.0 + kRobotSep + kRobotSepPorch) * kMs;
        const double u0 = v0 + (69.0 + kRobotSep + kRobotSepPorch) * kMs;
        leseScan(y0, 138.0 * kMs, W, p[0]);
        leseScan(v0, 69.0 * kMs, W, p[1]);
        leseScan(u0, 69.0 * kMs, W, p[2]);
        QRgb* zl = reinterpret_cast<QRgb*>(m_bild.scanLine(m_zeile));
        for (int x = 0; x < W; ++x) { zl[x] = ausYuv(p[0][x], p[1][x], p[2][x]); }
        break;
    }
    case Fam::Pd: {
        const double c0 = L + (kPdSync + kPdPorch) * kMs;
        const double sc = m.scanMs * kMs;
        leseScan(c0, sc, W, p[0]);              // Y (obere Zeile)
        leseScan(c0 + sc, sc, W, p[1]);         // R-Y
        leseScan(c0 + 2 * sc, sc, W, p[2]);     // B-Y
        leseScan(c0 + 3 * sc, sc, W, p[3]);     // Y (untere Zeile)
        for (int r = 0; r < 2; ++r) {
            const int row = m_zeile + r;
            if (row >= m.height) { continue; }
            const QVector<float>& y = (r == 0) ? p[0] : p[3];
            QRgb* zl = reinterpret_cast<QRgb*>(m_bild.scanLine(row));
            for (int x = 0; x < W; ++x) { zl[x] = ausYuv(y[x], p[1][x], p[2][x]); }
        }
        fertigeZeilen = 2;
        break;
    }
    }

    m_zeilenStart = L + lineSamples;
    m_zeile += (m.family == Fam::Pd) ? 2 : 1;
    if (m.family == Fam::Robot36 && fertigeZeilen == 2) { ersteZeile = m_zeile - 2; }
    for (int r = 0; r < fertigeZeilen; ++r) { emit lineDecoded(ersteZeile + r); }
    if (m_zeile >= m.height) {
        beende(true);
        return false;
    }
    return true;
}

void SstvDecoder::beende(bool vollstaendig)
{
    const QString name = m_modus ? m_modus->name : QString();
    const QImage bild = m_bild;
    const int rest = int(std::max<double>(0.0, double(m_naechster) - m_zeilenStart));
    Q_UNUSED(rest);
    m_zustand = Zustand::Suche;
    m_modus = nullptr;
    // Nach dem Bild neu suchen, ab hier.
    m_naechsterBlock = m_naechster / kBlock;
    m_laeufe.clear();
    m_aktKlasse = -1;
    m_wartKlasse = -1;
    emit imageFinished(bild, name, vollstaendig);
}

} // namespace Longpath
