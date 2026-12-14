// SPDX-License-Identifier: GPL-3.0-or-later
//
// tst_sstv -- SSTV-Empfang: VIS-Erkennung und Bildaufbau fuer alle elf
// Betriebsarten.
//
// Der Pruefstand erzeugt das Signal selbst (VIS-Kopf, Synchronimpulse,
// Zeilen mit Frequenz 1500..2300 Hz, phasenstetig) aus einem
// Farbverlauf-Bild, laesst den Dekoder darueber laufen und vergleicht
// das Bild. Gegenprobe: Rauschen darf keine Betriebsart melden. Nichts
// wird gesendet.
//
// Die Zeiten kommen aus der Modus-Tabelle des Dekoders: der Lauf prueft
// also den Signalweg, nicht die Tabelle gegen eine echte Aussendung.
//
// Modification history (Longpath):
//   2026-12-13 -- Angelegt von Ralph Martin Fischer (OE5SOS),
//                 AI-assisted implementation via Anthropic Claude.

#include <QtTest>
#include <QSignalSpy>

#include <cmath>
#include <random>

#include "core/AudioEngine.h"
#include "core/SstvDecoder.h"
#include "gui/applets/SstvDecoderApplet.h"
#include "models/RadioModel.h"
#include <QFile>
#include <QLabel>

using namespace Longpath;

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr int kRate = SstvDecoder::kSampleRate;

struct Seg { double hz; double ms; };

// Bild: R wachsend nach rechts, G nach unten, B konstant.
void rgbAt(int x, int y, int W, int H, double* r, double* g, double* b)
{
    *r = double(x) / (W - 1);
    *g = double(y) / (H - 1);
    *b = 0.5;
}

double hzFuer(double v) { return 1500.0 + 800.0 * std::clamp(v, 0.0, 1.0); }

void scan(QVector<Seg>& s, const QVector<double>& werte, double ms)
{
    const double je = ms / werte.size();
    for (double v : werte) { s.append({hzFuer(v), je}); }
}

void yuv(double r, double g, double b, double* Y, double* ry, double* by)
{
    *Y = 0.299 * r + 0.587 * g + 0.114 * b;
    *ry = ((r - *Y) * 255.0 / 1.402 + 128.0) / 255.0;
    *by = ((b - *Y) * 255.0 / 1.772 + 128.0) / 255.0;
}

QVector<Seg> bauen(const SstvMode& m)
{
    using F = SstvMode::Family;
    QVector<Seg> s;
    // Kopf
    s.append({0, 100});            // Stille/anderes
    s.append({1900, 300}); s.append({1200, 10}); s.append({1900, 300});
    s.append({1200, 30});
    int ones = 0;
    for (int k = 0; k < 7; ++k) {
        const int bit = (m.vis >> k) & 1; ones += bit;
        s.append({bit ? 1100.0 : 1300.0, 30});
    }
    s.append({(ones % 2) ? 1100.0 : 1300.0, 30});     // gerade Paritaet
    s.append({1200, 30});
    const int W = m.width, H = m.height;
    if (m.family == F::Scottie) { s.append({1200, 9}); }
    auto zeile = [&](int y, int c) {      // Farbe c: 0=R 1=G 2=B
        QVector<double> w(W);
        for (int x = 0; x < W; ++x) {
            double r, g, b; rgbAt(x, y, W, H, &r, &g, &b);
            w[x] = c == 0 ? r : (c == 1 ? g : b);
        }
        return w;
    };
    auto yz = [&](int y, int art) {       // art: 0=Y 1=R-Y 2=B-Y
        QVector<double> w(W);
        for (int x = 0; x < W; ++x) {
            double r, g, b; rgbAt(x, y, W, H, &r, &g, &b);
            double Y, ry, by; yuv(r, g, b, &Y, &ry, &by);
            w[x] = art == 0 ? Y : (art == 1 ? ry : by);
        }
        return w;
    };
    switch (m.family) {
    case F::Martin:
        for (int y = 0; y < H; ++y) {
            s.append({1200, 4.862}); s.append({1500, 0.572});
            scan(s, zeile(y, 1), m.scanMs); s.append({1500, 0.572});
            scan(s, zeile(y, 2), m.scanMs); s.append({1500, 0.572});
            scan(s, zeile(y, 0), m.scanMs); s.append({1500, 0.572});
        }
        break;
    case F::Scottie:
        for (int y = 0; y < H; ++y) {
            s.append({1500, 1.5}); scan(s, zeile(y, 1), m.scanMs);
            s.append({1500, 1.5}); scan(s, zeile(y, 2), m.scanMs);
            s.append({1200, 9.0}); s.append({1500, 1.5});
            scan(s, zeile(y, 0), m.scanMs);
        }
        break;
    case F::Robot36:
        for (int y = 0; y < H; ++y) {
            s.append({1200, 9}); s.append({1500, 3});
            scan(s, yz(y, 0), 88.0);
            s.append({(y % 2 == 0) ? 1500.0 : 2300.0, 4.5}); s.append({1900, 1.5});
            scan(s, yz(y, (y % 2 == 0) ? 1 : 2), 44.0);
        }
        break;
    case F::Robot72:
        for (int y = 0; y < H; ++y) {
            s.append({1200, 9}); s.append({1500, 3});
            scan(s, yz(y, 0), 138.0);
            s.append({1500, 4.5}); s.append({1900, 1.5}); scan(s, yz(y, 1), 69.0);
            s.append({2300, 4.5}); s.append({1900, 1.5}); scan(s, yz(y, 2), 69.0);
        }
        break;
    case F::Pd:
        for (int y = 0; y < H; y += 2) {
            s.append({1200, 20}); s.append({1500, 2.08});
            scan(s, yz(y, 0), m.scanMs);
            // Farbdifferenzen aus dem Mittel beider Zeilen (hier gleich genug)
            scan(s, yz(y, 1), m.scanMs);
            scan(s, yz(y, 2), m.scanMs);
            scan(s, yz(y + 1, 0), m.scanMs);
        }
        break;
    }
    s.append({1500, 30});
    return s;
}

QVector<float> synth(const QVector<Seg>& segs, double rauschen, unsigned seed = 1)
{
    QVector<float> out;
    std::mt19937 rng(seed);
    std::normal_distribution<double> nd(0.0, 1.0);
    double phase = 0.0, t = 0.0, grenze = 0.0;
    int i = 0;
    for (const Seg& sg : segs) { grenze += sg.ms; (void)sg; }
    double ende = 0.0;
    i = 0;
    double segEnde = segs.isEmpty() ? 0.0 : segs[0].ms;
    for (double n = 0;; n += 1.0) {
        t = n * 1000.0 / kRate;
        while (i < segs.size() && t >= segEnde) {
            ++i;
            if (i < segs.size()) { segEnde += segs[i].ms; }
        }
        if (i >= segs.size()) { ende = t; break; }
        const double hz = segs[i].hz;
        phase += 2.0 * kPi * hz / kRate;
        out.append(hz > 0 ? float(0.5 * std::sin(phase) + rauschen * nd(rng))
                          : float(rauschen * nd(rng)));
    }
    (void)ende;
    // Nachlauf, damit die letzte Zeile ausgewertet wird.
    for (int k = 0; k < kRate; ++k) {
        out.append(float(rauschen * nd(rng)));
    }
    return out;
}

double fehler(const QImage& bild, const SstvMode& m)
{
    double sum = 0.0; long n = 0;
    for (int y = 0; y < m.height; ++y) {
        const QRgb* z = reinterpret_cast<const QRgb*>(bild.constScanLine(y));
        for (int x = 4; x < m.width - 4; ++x) {
            double r, g, b; rgbAt(x, y, m.width, m.height, &r, &g, &b);
            sum += std::abs(qRed(z[x]) / 255.0 - r) + std::abs(qGreen(z[x]) / 255.0 - g)
                   + std::abs(qBlue(z[x]) / 255.0 - b);
            n += 3;
        }
    }
    return sum / n;
}

struct Ergebnis { QString name; bool komplett{false}; double fehler{1.0}; bool gesehen{false}; };

Ergebnis lauf(const SstvMode& m, double rauschen)
{
    SstvDecoder d;
    Ergebnis e;
    QObject::connect(&d, &SstvDecoder::modeDetected,
                     [&e](const QString& n, int, int) { e.gesehen = true; e.name = n; });
    QObject::connect(&d, &SstvDecoder::imageFinished,
                     [&](const QImage& b, const QString&, bool komplett) {
        e.komplett = komplett; e.fehler = fehler(b, m);
    });
    const QVector<float> in = synth(bauen(m), rauschen);
    for (int pos = 0; pos < in.size(); pos += 480) {
        d.feed(in.constData() + pos, std::min<int>(480, in.size() - pos));
    }
    return e;
}
} // namespace

class TstSstv : public QObject {
    Q_OBJECT
private slots:
    void tabelle()
    {
        QCOMPARE(SstvDecoder::modes().size(), 11);
        for (const SstvMode& m : SstvDecoder::modes()) {
            QCOMPARE(SstvDecoder::modeForVis(m.vis)->name, m.name);
        }
        // Bekannte Gesamtzeiten (ms): Martin M1 446,446; Scottie S1 428,22;
        // Robot36 150; PD120 508,48.
        QVERIFY(std::abs(SstvDecoder::modeForVis(44)->lineMs - 446.446) < 1e-3);
        QVERIFY(std::abs(SstvDecoder::modeForVis(60)->lineMs - 428.22) < 1e-3);
        QVERIFY(std::abs(SstvDecoder::modeForVis(95)->lineMs - 508.48) < 1e-3);
    }

    void alleBetriebsarten_data()
    {
        QTest::addColumn<int>("vis");
        for (const SstvMode& m : SstvDecoder::modes()) {
            QTest::newRow(qPrintable(m.name)) << m.vis;
        }
    }
    void alleBetriebsarten()
    {
        QFETCH(int, vis);
        const SstvMode& m = *SstvDecoder::modeForVis(vis);
        const Ergebnis e = lauf(m, 0.0);
        QVERIFY(e.gesehen);
        QCOMPARE(e.name, m.name);
        QVERIFY(e.komplett);
        QVERIFY2(e.fehler < 0.06, qPrintable(QStringLiteral("Fehler %1").arg(e.fehler)));
    }

    void mitRauschen()
    {
        const SstvMode& m = *SstvDecoder::modeForVis(44);
        const Ergebnis e = lauf(m, 0.03);
        QVERIFY(e.gesehen && e.komplett);
        QVERIFY2(e.fehler < 0.12, qPrintable(QStringLiteral("Fehler %1").arg(e.fehler)));
    }

    // Das Fenster: Ton hinein, Bild im Feld, PNG im Datenordner.
    void appletSpeichertBild()
    {
        QStandardPaths::setTestModeEnabled(true);
        RadioModel radio;
        SstvDecoderApplet a(&radio);
        const SstvMode& m = *SstvDecoder::modeForVis(40);        // Martin M2: kurz
        QVector<float> m12 = synth(bauen(m), 0.0);
        QVector<float> st;
        st.reserve(m12.size() * 8);
        for (float x : m12) { for (int k = 0; k < 4; ++k) { st.append(x); st.append(x); } }
        a.feedForTest(st.constData(), int(st.size() / 2));
        QVERIFY(!a.letzteDateiForTest().isEmpty());
        QVERIFY(QFile::exists(a.letzteDateiForTest()));
        QVERIFY(a.bildForTest()->pixmap().isNull() == false);
    }

    // Der ganze Weg wie im Betrieb: Ton (48 kHz Stereo) geht durch
    // AudioEngine::rxBlockReady in den Abgriff, der Takt des Fensters leert
    // den Ring, Dekoder, Bild, PNG. Nur die Tonquelle ist nachgebaut;
    // der Ring fasst nur eine Sekunde, darum in kleinen Stuecken.
    void appletUeberDenTonabgriff()
    {
        QStandardPaths::setTestModeEnabled(true);
        RadioModel radio;
        const int id = radio.addSlice();
        SliceModel* slice = radio.sliceById(id);
        QVERIFY(slice);
        slice->setFrequency(14'230'000);
        slice->setDspMode(DSPMode::USB);
        SstvDecoderApplet a(&radio);
        a.setSlice(slice);
        a.show();
        const SstvMode& m = *SstvDecoder::modeForVis(8);         // Robot 36
        const QVector<float> m12 = synth(bauen(m), 0.0);
        QVector<float> st;
        st.reserve(m12.size() * 8);
        for (float x : m12) { for (int k = 0; k < 4; ++k) { st.append(x); st.append(x); } }
        const int frames = int(st.size() / 2);
        constexpr int kStueck = 4800;                             // 100 ms
        for (int pos = 0; pos < frames; pos += kStueck) {
            const int n = std::min(kStueck, frames - pos);
            radio.audioEngine()->rxBlockReady(id, st.constData() + pos * 2, n);
            QTest::qWait(60);                                     // Takt 50 ms
        }
        QTest::qWait(300);
        QVERIFY2(!a.letzteDateiForTest().isEmpty(), "kein Bild ueber den Tonabgriff");
        QVERIFY(QFile::exists(a.letzteDateiForTest()));
    }

    void gegenprobeRauschen()
    {
        SstvDecoder d;
        QSignalSpy spy(&d, &SstvDecoder::modeDetected);
        QVector<float> n(kRate * 60);
        std::mt19937 rng(11);
        std::normal_distribution<float> nd(0.0f, 0.3f);
        for (float& x : n) { x = nd(rng); }
        for (int pos = 0; pos < n.size(); pos += 480) {
            d.feed(n.constData() + pos, std::min<int>(480, n.size() - pos));
        }
        QCOMPARE(spy.count(), 0);
    }
};

QTEST_MAIN(TstSstv)
#include "tst_sstv.moc"
