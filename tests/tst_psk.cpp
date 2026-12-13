// SPDX-License-Identifier: GPL-3.0-or-later
//
// tst_psk -- PSK31/PSK63-Empfang: Varicode und Dekoder.
//
// Der Pruefstand erzeugt das BPSK-Signal selbst (Text -> Varicode ->
// differentielle Phase mit Cosinus-Huelle an den Umkehrungen) und gibt
// es dem Dekoder. Gegenprobe: reines Rauschen darf keinen Text liefern.
// Nichts wird gesendet, kein Funkgeraet noetig.
//
// Modification history (Longpath):
//   2026-12-13 -- Angelegt von Ralph Martin Fischer (OE5SOS),
//                 AI-assisted implementation via Anthropic Claude.

#include <QtTest>

#include <cmath>
#include <random>

#include "core/AudioEngine.h"
#include "core/PskDecoder.h"
#include "core/PskSucher.h"
#include "core/PskVaricode.h"
#include "gui/applets/PskDecoderApplet.h"
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include "models/RadioModel.h"

using namespace Longpath;

namespace {

constexpr double kPi = 3.14159265358979323846;   // M_PI fehlt unter MSVC

QVector<float> modulate(const QString& text, double baud, double hz,
                        double rauschen, unsigned seed = 7)
{
    const int rate = PskDecoder::kSampleRate;
    const int sym = int(std::lround(rate / baud));
    // Fuehrung aus Einsen (Leerlauf), dann der Text, dann Nachlauf.
    QString bits = QString(160, QLatin1Char('0'))   // Nullen = dauernde Umkehr
                 + PskVaricode::kodiere(text) + QString(160, QLatin1Char('0'));
    QVector<float> out;
    double phase = 0.0, w = 0.0;
    int vorz = 1;
    std::mt19937 rng(seed);
    std::normal_distribution<double> nd(0.0, 1.0);
    int vorzAlt = 1;
    for (int b = 0; b < bits.size(); ++b) {
        const bool umkehr = bits[b] == QLatin1Char('0');
        vorzAlt = vorz;
        if (umkehr) { vorz = -vorz; }
        for (int i = 0; i < sym; ++i) {
            double amp = 1.0;
            if (umkehr) {
                // Von der alten zur neuen Lage ueber einen Cosinus.
                amp = std::cos(kPi * i / sym);
                amp = amp * vorzAlt;      // Anfang: alte Lage, Ende: neue
            } else {
                amp = vorz;
            }
            double s = amp * std::sin(phase);
            phase += 2.0 * kPi * hz / rate;
            (void)w;
            out.append(float(0.5 * s + rauschen * nd(rng)));
        }
    }
    return out;
}

QString dekodiere(PskDecoder& d, const QVector<float>& in)
{
    QString text;
    QObject::connect(&d, &PskDecoder::textDecoded,
                     [&text](const QString& t) { text += t; });
    for (int pos = 0; pos < in.size(); pos += 480) {
        d.feed(in.constData() + pos, std::min<int>(480, in.size() - pos));
    }
    return text;
}

} // namespace

class TstPsk : public QObject {
    Q_OBJECT
private slots:
    void varicodeRundlauf()
    {
        for (int c = 0; c < 128; ++c) {
            const QString b = PskVaricode::bits(char(c));
            QVERIFY(!b.isEmpty());
            QVERIFY(b.startsWith(QLatin1Char('1')) && b.endsWith(QLatin1Char('1')));
            QVERIFY(!b.contains(QStringLiteral("00")));
            quint32 v = 0;
            for (QChar ch : b) { v = (v << 1) | quint32(ch == QLatin1Char('1')); }
            QCOMPARE(PskVaricode::zeichen(v), c);
        }
        QCOMPARE(PskVaricode::bits('e'), QStringLiteral("11"));
        QCOMPARE(PskVaricode::bits(' '), QStringLiteral("1"));
    }

    void psk31Sauber()
    {
        PskDecoder d;
        d.setMode(PskDecoder::Mode::Psk31);
        d.setCenterHz(1000.0);
        const QString soll = QStringLiteral("CQ CQ DE OE5SOS PSE K");
        const QString ist = dekodiere(d, modulate(soll, 31.25, 1000.0, 0.0));
        QVERIFY2(ist.contains(soll), qPrintable(QStringLiteral("bekam: ") + ist));
    }

    void psk31MitRauschenUndVersatz()
    {
        PskDecoder d;
        d.setMode(PskDecoder::Mode::Psk31);
        d.setCenterHz(1000.0);
        const QString soll = QStringLiteral("THE QUICK BROWN FOX 73");
        // 5 Hz daneben: die Nachfuehrung muss es auffangen.
        const QString ist = dekodiere(d, modulate(soll, 31.25, 1005.0, 0.15));
        QVERIFY2(ist.contains(soll), qPrintable(QStringLiteral("bekam: ") + ist));
    }

    void psk31NurVersatz()
    {
        PskDecoder d;
        d.setCenterHz(1000.0);
        const QString soll = QStringLiteral("THE QUICK BROWN FOX 73");
        const QString ist = dekodiere(d, modulate(soll, 31.25, 1005.0, 0.0));
        QVERIFY2(ist.contains(soll), qPrintable(QStringLiteral("bekam: ") + ist));
    }

    void psk31NurRauschen()
    {
        PskDecoder d;
        d.setCenterHz(1000.0);
        const QString soll = QStringLiteral("THE QUICK BROWN FOX 73");
        const QString ist = dekodiere(d, modulate(soll, 31.25, 1000.0, 0.15));
        QVERIFY2(ist.contains(soll), qPrintable(QStringLiteral("bekam: ") + ist));
    }

    void psk63Sauber()
    {
        PskDecoder d;
        d.setMode(PskDecoder::Mode::Psk63);
        d.setCenterHz(1500.0);
        const QString soll = QStringLiteral("Hello from Longpath 599");
        const QString ist = dekodiere(d, modulate(soll, 62.5, 1500.0, 0.0));
        QVERIFY2(ist.contains(soll), qPrintable(QStringLiteral("bekam: ") + ist));
    }

    // Das Fenster: Stereo-48-kHz-Ton hinein, Text im Feld.
    void appletZeigtText()
    {
        RadioModel radio;
        PskDecoderApplet a(&radio);
        a.toneForTest()->setValue(1000);
        const QString soll = QStringLiteral("CQ DE OE5SOS");
        const QVector<float> m12 = modulate(soll, 31.25, 1000.0, 0.0);
        // 12 kHz -> 48 kHz (Wiederholung genuegt fuer den Pruefstand;
        // der Umtaster filtert) und Stereo.
        QVector<float> st;
        st.reserve(m12.size() * 8);
        for (float x : m12) {
            for (int k = 0; k < 4; ++k) { st.append(x); st.append(x); }
        }
        a.feedForTest(st.constData(), int(st.size() / 2));
        QVERIFY2(a.textForTest()->toPlainText().contains(soll),
                 qPrintable(a.textForTest()->toPlainText()));
    }

    // Der ganze Weg wie im Betrieb: Ton geht durch AudioEngine::rxBlockReady
    // in den Abgriff, der Takt des Fensters leert den Ring, Dekoder, Text.
    void appletUeberDenTonabgriff()
    {
        RadioModel radio;
        const int id = radio.addSlice();
        SliceModel* slice = radio.sliceById(id);
        QVERIFY(slice);
        slice->setFrequency(14'070'000);
        slice->setDspMode(DSPMode::DIGU);
        PskDecoderApplet a(&radio);
        a.setSlice(slice);
        a.show();
        a.toneForTest()->setValue(1000);
        const QString soll = QStringLiteral("CQ DE OE5SOS");
        const QVector<float> m12 = modulate(soll, 31.25, 1000.0, 0.0);
        QVector<float> st;
        st.reserve(m12.size() * 8);
        for (float x : m12) { for (int k = 0; k < 4; ++k) { st.append(x); st.append(x); } }
        st.append(QVector<float>(48000 * 2, 0.0f));
        const int frames = int(st.size() / 2);
        constexpr int kStueck = 4800;
        for (int pos = 0; pos < frames; pos += kStueck) {
            const int n = std::min(kStueck, frames - pos);
            radio.audioEngine()->rxBlockReady(id, st.constData() + pos * 2, n);
            QTest::qWait(60);
        }
        QTest::qWait(300);
        QVERIFY2(a.textForTest()->toPlainText().contains(soll),
                 qPrintable(a.textForTest()->toPlainText()));
    }

    // 2026-12-13, Martin: „das sollte automatisch gehen". Zwei Spuren
    // im Rauschen: der Sucher findet beide.
    void sucherFindetSpuren()
    {
        const QVector<float> a = modulate(QStringLiteral("CQ DE OE5SOS CQ DE OE5SOS"), 31.25, 1650.0, 0.0);
        const QVector<float> b = modulate(QStringLiteral("TEST DE DL2ABC TEST"), 31.25, 700.0, 0.0, 3);
        const int n = int(std::min(a.size(), b.size()));
        QVector<float> x(n);
        std::mt19937 rng(5);
        std::normal_distribution<float> nd(0.0f, 0.25f);
        for (int i = 0; i < n; ++i) {
            // dazu ein Stoertraeger bei 1200 Hz: keine Spur
            x[i] = a[i] + 0.6f * b[i] + 0.4f * float(std::sin(2.0 * kPi * 1200.0 * i / PskDecoder::kSampleRate)) + nd(rng);
        }
        PskSucher s;
        s.feed(x.constData(), PskDecoder::kSampleRate * 4);
        const QVector<double> k = s.kandidaten();
        QVERIFY2(k.size() >= 2, qPrintable(QString::number(k.size())));
        QVERIFY2(std::abs(k[0] - 1650.0) < 8.0, qPrintable(QString::number(k[0])));
        QVERIFY2(std::abs(k[1] - 700.0) < 8.0, qPrintable(QString::number(k[1])));
        for (double hz : k) { QVERIFY2(std::abs(hz - 1200.0) > 30.0, "Stoertraeger als Spur gemeldet"); }
    }

    void sucherImRauschenLeer()
    {
        QVector<float> n(PskDecoder::kSampleRate * 10);
        std::mt19937 rng(11);
        std::normal_distribution<float> nd(0.0f, 0.3f);
        for (float& x : n) { x = nd(rng); }
        PskSucher s;
        s.feed(n.constData(), int(n.size()));
        QVERIFY2(s.kandidaten().isEmpty(), qPrintable(QString::number(s.kandidaten().size())));
    }

    // Auto: das Fenster steht auf 1000 Hz, die Station auf 1650 Hz --
    // es findet sie allein und liest den Text.
    void autoFindetDieSpur()
    {
        RadioModel radio;
        PskDecoderApplet a(&radio);
        a.toneForTest()->setValue(1000);
        QVERIFY(a.autoForTest()->isChecked());
        const QString soll = QStringLiteral("CQ DE OE5SOS OE5SOS PSE K");
        const QVector<float> m12 = modulate(soll + QLatin1Char(' ') + soll + QLatin1Char(' ') + soll,
                                            31.25, 1650.0, 0.1);
        QVector<float> st;
        st.reserve(m12.size() * 8);
        for (float x : m12) {
            for (int k = 0; k < 4; ++k) { st.append(x); st.append(x); }
        }
        // In 50-ms-Happen wie im Betrieb.
        const int happen = 48000 / 20;
        for (int pos = 0; pos < st.size() / 2; pos += happen) {
            a.feedForTest(st.constData() + 2 * pos, std::min<int>(happen, int(st.size() / 2) - pos));
        }
        QVERIFY2(std::abs(a.toneForTest()->value() - 1650) < 10,
                 qPrintable(QString::number(a.toneForTest()->value())));
        QVERIFY2(a.textForTest()->toPlainText().contains(soll),
                 qPrintable(a.textForTest()->toPlainText()));
    }

    void gegenprobeRauschen()
    {
        PskDecoder d;
        d.setMode(PskDecoder::Mode::Psk31);
        d.setCenterHz(1000.0);
        d.setSquelch(60);
        // 30 s reines Rauschen.
        const QVector<float> r = modulate(QString(), 31.25, 1000.0, 0.3)
                                   .mid(0, 0);
        QVector<float> n(PskDecoder::kSampleRate * 30);
        std::mt19937 rng(99);
        std::normal_distribution<float> nd(0.0f, 0.3f);
        for (float& x : n) { x = nd(rng); }
        const QString ist = dekodiere(d, n);
        QVERIFY2(ist.size() <= 2, qPrintable(QStringLiteral("Phantomtext: ") + ist));
    }
};

QTEST_MAIN(TstPsk)
#include "tst_psk.moc"
