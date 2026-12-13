// SPDX-License-Identifier: GPL-3.0-or-later
//
// tst_aprs -- Packet-Radio/APRS-Empfang: CRC, AX.25, APRS-Auswertung,
// AFSK-1200-Dekoder und Fenster.
//
// Das Signal baut der Pruefstand selbst (Rahmen -> HDLC mit Bitstopfen
// -> NRZI -> phasenstetige 1200/2200 Hz). Gegenprobe: Rauschen und ein
// Rahmen mit gekipptem Bit duerfen keinen Rahmen liefern. Nichts wird
// gesendet.
//
// Modification history (Longpath):
//   2026-12-13 -- Angelegt von Ralph Martin Fischer (OE5SOS),
//                 AI-assisted implementation via Anthropic Claude.

#include <QtTest>
#include <QPlainTextEdit>
#include <QTableWidget>

#include <cmath>
#include <random>

#include "core/AprsDecoder.h"
#include "core/AudioEngine.h"
#include "core/Ax25Aprs.h"
#include "gui/applets/AprsDecoderApplet.h"
#include "models/RadioModel.h"

using namespace Longpath;

namespace {
constexpr double kPi = 3.14159265358979323846;

// Rahmen samt FCS -> Bits (mit Flaggen davor/dahinter, Bitstopfen).
QVector<int> hdlcBits(const QByteArray& rahmen, int flagsVor = 40)
{
    QVector<int> b;
    auto flag = [&b]() { const int f[8] = {0,1,1,1,1,1,1,0}; for (int x : f) { b.append(x); } };
    for (int i = 0; i < flagsVor; ++i) { flag(); }
    int einsen = 0;
    for (char c : rahmen) {
        for (int k = 0; k < 8; ++k) {
            const int bit = (quint8(c) >> k) & 1;
            b.append(bit);
            if (bit) { if (++einsen == 5) { b.append(0); einsen = 0; } } else { einsen = 0; }
        }
    }
    for (int i = 0; i < 4; ++i) { flag(); }
    return b;
}

// NRZI + AFSK, 12 kHz. `baudFaktor` verstimmt den Takt des Senders.
QVector<float> afsk(const QVector<int>& bits, double rauschen, double baudFaktor = 1.0,
                    unsigned seed = 3)
{
    QVector<float> out;
    std::mt19937 rng(seed);
    std::normal_distribution<double> nd(0.0, 1.0);
    const double samplesProBit = 10.0 / baudFaktor;
    int pegel = 1;     // Mark
    double phase = 0.0, rest = 0.0;
    out.append(QVector<float>(600, 0.0f));
    for (int b : bits) {
        if (b == 0) { pegel = 1 - pegel; }
        const double f = pegel ? 1200.0 : 2200.0;
        rest += samplesProBit;
        while (rest >= 1.0) {
            rest -= 1.0;
            phase += 2.0 * kPi * f / 12000.0;
            out.append(float(0.5 * std::sin(phase) + rauschen * nd(rng)));
        }
    }
    out.append(QVector<float>(600, 0.0f));
    return out;
}

QVector<Ax25Frame> dekodiere(const QVector<float>& in, int* schlecht = nullptr)
{
    AprsDecoder d;
    QVector<Ax25Frame> r;
    QObject::connect(&d, &AprsDecoder::frameDecoded,
                     [&r](const Ax25Frame& f, const QByteArray&) { r.append(f); });
    for (int pos = 0; pos < in.size(); pos += 480) {
        d.feed(in.constData() + pos, std::min<int>(480, in.size() - pos));
    }
    if (schlecht) { *schlecht = d.framesBad(); }
    return r;
}
} // namespace

class TstAprs : public QObject {
    Q_OBJECT
private slots:
    void crcBekannterWert()
    {
        // CRC-16/X.25 von „123456789" ist 0x906E.
        QCOMPARE(Ax25Aprs::crc16("123456789"), quint16(0x906E));
    }

    void rahmenRundlauf()
    {
        const QByteArray roh = Ax25Aprs::buildFrame(
            QStringLiteral("OE5SOS-9"), QStringLiteral("APRS"),
            {QStringLiteral("WIDE1-1"), QStringLiteral("WIDE2-1")},
            "!4813.50N/01346.20E>Test");
        const Ax25Frame f = Ax25Aprs::parseFrame(roh.left(roh.size() - 2));
        QVERIFY(f.valid);
        QCOMPARE(f.source, QStringLiteral("OE5SOS-9"));
        QCOMPARE(f.dest, QStringLiteral("APRS"));
        QCOMPARE(f.digis.size(), 2);
        QCOMPARE(f.digis[1], QStringLiteral("WIDE2-1"));
        const AprsInfo a = Ax25Aprs::parseAprs(f);
        QVERIFY(a.hasPosition);
        QVERIFY(std::abs(a.lat - (48.0 + 13.5 / 60.0)) < 1e-6);
        QVERIFY(std::abs(a.lon - (13.0 + 46.2 / 60.0)) < 1e-6);
        QCOMPARE(a.symbolCode, QChar('>'));
        QCOMPARE(a.text, QStringLiteral("Test"));
    }

    void aprsNachricht()
    {
        Ax25Frame f; f.info = ":OE5ABC   :Hallo Welt{12";
        const AprsInfo a = Ax25Aprs::parseAprs(f);
        QCOMPARE(a.type, AprsInfo::Type::Message);
        QCOMPARE(a.addressee, QStringLiteral("OE5ABC"));
        QCOMPARE(a.text, QStringLiteral("Hallo Welt"));
        QCOMPARE(a.messageNo, QStringLiteral("12"));
    }

    void micE()
    {
        // 33°25.64'N, 12°07.74'W, ohne +100: Ziel „S32U6T"?? hier nach der
        // Spezifikation selbst gebaut: Ziffern 3,3,2,5,6,4; Zeichen 4 (Nord),
        // und 6 (West) gross geschrieben.
        Ax25Frame f;
        f.dest = QStringLiteral("S32U6T");
        // Informationsfeld: DTI, Laenge 12+28, Minuten 7+28, Hundertstel 74+28,
        // Geschwindigkeit 20 kn / Kurs 251: sp-Byte1 = 2+28, Byte2 = (0*10+2)+28... gem. Spec
        QByteArray i;
        i.append('`');
        i.append(char(12 + 28));
        i.append(char(7 + 28));
        i.append(char(74 + 28));
        // 20 kn = 0*100+20 -> Byte4 = (20/10)+28 = 30; Kurs 251:
        // Byte5 = (20 % 10)*10 + 251/100 +28 = 0*10+2+28 = 30; Byte6 = 51+28
        i.append(char(2 + 28));
        i.append(char((0) * 10 + 2 + 28));
        i.append(char(51 + 28));
        i.append('>'); i.append('/');
        f.info = i;
        const AprsInfo a = Ax25Aprs::parseAprs(f);
        QCOMPARE(a.type, AprsInfo::Type::MicE);
        // Der Pruefstand hat das Ziel absichtlich mit S=3 gebaut; Zeichen 5
        // ist '6' (Ziffer) -> kein +100.
        QVERIFY(std::abs(a.lat - (33.0 + 25.64 / 60.0)) < 1e-6);
        QVERIFY(std::abs(a.lon - (-(12.0 + 7.74 / 60.0))) < 1e-6);
        QCOMPARE(a.speedKnots, 20);
        QCOMPARE(a.course, 251);
    }

    void afskSauber()
    {
        const QByteArray roh = Ax25Aprs::buildFrame(
            QStringLiteral("OE5SOS-9"), QStringLiteral("APRS"),
            {QStringLiteral("WIDE1-1")}, "!4813.50N/01346.20E>Longpath");
        int schlecht = 0;
        const auto r = dekodiere(afsk(hdlcBits(roh), 0.0), &schlecht);
        QCOMPARE(r.size(), 1);
        QCOMPARE(r[0].source, QStringLiteral("OE5SOS-9"));
        QVERIFY(r[0].info.endsWith("Longpath"));
    }

    void afskMitRauschenUndTaktabweichung()
    {
        const QByteArray roh = Ax25Aprs::buildFrame(
            QStringLiteral("DL1ABC"), QStringLiteral("APRS"), {},
            ":OE5ABC   :Servus{5");
        // Mehrere Rahmen hintereinander, 1,5 % Takt-Abweichung, maessiges Rauschen.
        QVector<int> bits;
        for (int k = 0; k < 6; ++k) { bits += hdlcBits(roh, k == 0 ? 40 : 6); }
        const auto r = dekodiere(afsk(bits, 0.12, 1.015), nullptr);
        QVERIFY2(r.size() >= 5, qPrintable(QStringLiteral("nur %1").arg(r.size())));
    }

    void gegenprobeRauschenUndGekipptesBit()
    {
        // Reines Rauschen: kein Rahmen.
        QVector<float> n(12000 * 20);
        std::mt19937 rng(5);
        std::normal_distribution<float> nd(0.0f, 0.3f);
        for (float& x : n) { x = nd(rng); }
        QCOMPARE(dekodiere(n).size(), 0);

        // Ein Rahmen mit einem gekippten Datenbit: die Pruefsumme muss ihn abweisen.
        QByteArray roh = Ax25Aprs::buildFrame(QStringLiteral("DL1ABC"),
            QStringLiteral("APRS"), {}, ">Status");
        roh[12] = char(roh[12] ^ 0x04);
        int schlecht = 0;
        const auto r = dekodiere(afsk(hdlcBits(roh), 0.0), &schlecht);
        QCOMPARE(r.size(), 0);
        QVERIFY(schlecht >= 1);
    }

    void appletZeigtRahmen()
    {
        RadioModel radio;
        AprsDecoderApplet a(&radio);
        const QByteArray roh = Ax25Aprs::buildFrame(
            QStringLiteral("OE5SOS-9"), QStringLiteral("APRS"), {},
            "!4813.50N/01346.20E>Hallo");
        QVector<float> m12 = afsk(hdlcBits(roh), 0.0);
        // Der Umtaster haelt einen Rest zurueck: danach Stille nachschieben.
        m12.append(QVector<float>(12000, 0.0f));
        QVector<float> st;
        for (float x : m12) { for (int k = 0; k < 4; ++k) { st.append(x); st.append(x); } }
        a.feedForTest(st.constData(), int(st.size() / 2));
        QCOMPARE(a.tabelleForTest()->rowCount(), 1);
        QVERIFY(a.tabelleForTest()->item(0, 1)->text().contains(QStringLiteral("OE5SOS-9")));
    }
    // Der ganze Weg wie im Betrieb: Ton geht durch AudioEngine::rxBlockReady
    // in den Abgriff, der Takt des Fensters leert den Ring, Dekoder, Tabelle.
    void appletUeberDenTonabgriff()
    {
        RadioModel radio;
        const int id = radio.addSlice();
        SliceModel* slice = radio.sliceById(id);
        QVERIFY(slice);
        slice->setFrequency(144'800'000);
        slice->setDspMode(DSPMode::FM);
        AprsDecoderApplet a(&radio);
        a.setSlice(slice);
        a.show();
        const QByteArray roh = Ax25Aprs::buildFrame(
            QStringLiteral("OE5SOS-9"), QStringLiteral("APRS"), {},
            "!4813.50N/01346.20E>Hallo");
        QVector<float> m12 = afsk(hdlcBits(roh), 0.0);
        m12.append(QVector<float>(12000, 0.0f));
        QVector<float> st;
        for (float x : m12) { for (int k = 0; k < 4; ++k) { st.append(x); st.append(x); } }
        const int frames = int(st.size() / 2);
        constexpr int kStueck = 4800;
        for (int pos = 0; pos < frames; pos += kStueck) {
            const int n = std::min(kStueck, frames - pos);
            radio.audioEngine()->rxBlockReady(id, st.constData() + pos * 2, n);
            QTest::qWait(60);
        }
        QTest::qWait(300);
        QCOMPARE(a.tabelleForTest()->rowCount(), 1);
        QVERIFY(a.tabelleForTest()->item(0, 1)->text().contains(QStringLiteral("OE5SOS-9")));
    }
};

QTEST_MAIN(TstAprs)
#include "tst_aprs.moc"
