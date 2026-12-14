// SPDX-License-Identifier: GPL-3.0-or-later
//
// RTTY decoder sensitivity mapping (gui/RttyDecoderSensitivity.h): slider
// 0..100 -> confidence threshold 0.50..0.95 on RttyDecoder's own [0.5, 1.0]
// confidence scale. Adapted from AetherSDR's own
// tests/rtty_decoder_sensitivity_test.cpp (same formula, same expected
// values -- see RttyDecoderSensitivity.h for the full attribution).

#include <QtTest>

#include "gui/RttyDecoderSensitivity.h"

using namespace Longpath;

static_assert(rttyConfThresholdFor(0) == 0.5f,
              "0 = show everything: the threshold is the confidence floor");
static_assert(rttyConfThresholdFor(100) == 0.95f,
              "100 = only near-certain copy");
// Longpath 2026-12-01: the default is the squelch, no longer the no-op 0.
// Operator at the Flex saw noise garbage at "NO LOCK" with 0. 22 puts the
// threshold between noise (<= 0.55) and RTTY from 0 dB (>= 0.58), measured
// in tst_rtty_rauschsperre.
static_assert(kRttySensitivityDefault == 22,
              "the default is the measured squelch point");
static_assert(rttyConfThresholdFor(kRttySensitivityDefault) > 0.55f
                  && rttyConfThresholdFor(kRttySensitivityDefault) < 0.60f,
              "default threshold sits between noise and RTTY at 0 dB");

class TstRttyDecoderSensitivity : public QObject
{
    Q_OBJECT

private slots:
    void thresholdMatchesKnownPoints_data()
    {
        QTest::addColumn<int>("sens");
        QTest::addColumn<float>("expected");

        QTest::newRow("floor/off") << 0   << 0.500f;
        QTest::newRow("default (squelch)") << 22 << 0.599f;
        QTest::newRow("documented starting value (~3dB lock point)") << 38 << 0.671f;
        QTest::newRow("midpoint") << 50  << 0.725f;
        QTest::newRow("ceiling") << 100 << 0.950f;
        QTest::newRow("clamped below") << -5  << 0.500f;
        QTest::newRow("clamped above") << 250 << 0.950f;
    }

    void thresholdMatchesKnownPoints()
    {
        QFETCH(int, sens);
        QFETCH(float, expected);
        QCOMPARE_LT(std::abs(rttyConfThresholdFor(sens) - expected), 0.0005f);
    }

    void thresholdIsStrictlyMonotonic()
    {
        // More sensitivity never lets MORE noise through.
        for (int s = 1; s <= 100; ++s) {
            QVERIFY2(rttyConfThresholdFor(s) > rttyConfThresholdFor(s - 1),
                     qPrintable(QStringLiteral("not strictly increasing at %1").arg(s)));
        }
    }
};

QTEST_MAIN(TstRttyDecoderSensitivity)
#include "tst_rtty_decoder_sensitivity.moc"
