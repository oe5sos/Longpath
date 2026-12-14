// =================================================================
// tests/tst_zero_beat.cpp  (Longpath)
// =================================================================
// Zero beat aus dem Ton (2026-12-13): ein kuenstlicher Ton in DIGU,
// USB und LSB muss die Verschiebung ergeben, die Thetis' Tabelle
// verlangt -- und die Scheibe wirklich dorthin stellen (oder die RIT).
//
// Modification history (Longpath):
//   2026-12-13 — Original fuer Longpath von Martin Fischer (OE5SOS),
//                KI-gestuetzt ueber Anthropic Claude (Claude Code).
// =================================================================

#include <QSignalSpy>
#include <QtTest>

#include "core/AppSettings.h"
#include "core/WdspTypes.h"
#include "core/ZeroBeatService.h"
#include "models/SliceModel.h"

#include <cmath>
#include <random>

using namespace Longpath;

namespace {

constexpr double kPi = 3.14159265358979323846;

// 12 kHz mono: ein Ton bei `hz` und etwas Rauschen.
QVector<float> ton(double hz, int n, double rauschen = 0.05)
{
    std::mt19937 rng(7);
    std::normal_distribution<double> nd(0.0, rauschen);
    QVector<float> v(n);
    for (int i = 0; i < n; ++i) {
        v[i] = float(0.5 * std::sin(2.0 * kPi * hz * i / 12000.0) + nd(rng));
    }
    return v;
}

// Das Tonspektrum, wie der Dienst es mittelt (ein Fenster, Hann).
QVector<double> spektrum(double hz)
{
    const int n = ZeroBeatService::kFftSize;
    const QVector<float> v = ton(hz, n);
    QVector<double> p(n / 2 + 1, 0.0);
    for (int k = 0; k <= n / 2; ++k) {
        double re = 0.0;
        double im = 0.0;
        for (int i = 0; i < n; ++i) {
            const double w = 0.5 - 0.5 * std::cos(2.0 * kPi * i / (n - 1));
            const double a = -2.0 * kPi * k * i / n;
            re += v[i] * w * std::cos(a);
            im += v[i] * w * std::sin(a);
        }
        p[k] = re * re + im * im;
    }
    return p;
}

} // namespace

class TstZeroBeat : public QObject {
    Q_OBJECT
private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
    }

    // DIGU: Ziel 1500 Hz. Ein Ton bei 1485 Hz -> etwa -15 (eine Bin 2,93 Hz).
    void diguAuf1500()
    {
        int delta = 0;
        QVERIFY(ZeroBeatService::rechne(spektrum(1485.0), int(DSPMode::DIGU), 100, 3000,
                                        600, &delta));
        QVERIFY2(std::abs(delta - (-15)) <= 4, qPrintable(QString::number(delta)));
    }

    // USB mit CW-Tonhoehe 600 im Durchlass: Ton 1000 -> +400.
    void usbAufTonhoehe()
    {
        int delta = 0;
        QVERIFY(ZeroBeatService::rechne(spektrum(1000.0), int(DSPMode::USB), 100, 2900,
                                        600, &delta));
        QVERIFY2(std::abs(delta - 400) <= 4, qPrintable(QString::number(delta)));
    }

    // LSB: dieselbe Tonhoehe liegt auf RF unterhalb, der Filter ist negativ.
    // Ton 1000 Hz im Ohr = RF -1000, Ziel -600 -> -400. Prueft die Spiegelung.
    void lsbGespiegelt()
    {
        int delta = 0;
        QVERIFY(ZeroBeatService::rechne(spektrum(1000.0), int(DSPMode::LSB), -2900, -100,
                                        600, &delta));
        QVERIFY2(std::abs(delta - (-400)) <= 4, qPrintable(QString::number(delta)));
    }

    // CWU: Tonhoehe 600, Ton 640 -> +40.
    void cwuAufTonhoehe()
    {
        int delta = 0;
        QVERIFY(ZeroBeatService::rechne(spektrum(640.0), int(DSPMode::CWU), 350, 850,
                                        600, &delta));
        QVERIFY2(std::abs(delta - 40) <= 4, qPrintable(QString::number(delta)));
    }

    // Ein staerkerer Ton AUSSERHALB des Filters darf nicht gewinnen.
    void nurImDurchlass()
    {
        QVector<double> p = spektrum(1485.0);
        const QVector<double> stoer = spektrum(3500.0);
        for (int k = 0; k < p.size(); ++k) { p[k] += 10.0 * stoer[k]; }
        int delta = 0;
        QVERIFY(ZeroBeatService::rechne(p, int(DSPMode::DIGU), 100, 3000, 600, &delta));
        QVERIFY2(std::abs(delta - (-15)) <= 4, qPrintable(QString::number(delta)));
    }

    // AM/FM: abgelehnt, mit Grund, ohne Messung.
    void amAbgelehnt()
    {
        ZeroBeatService zb(nullptr);
        SliceModel s(0);
        s.setDspMode(DSPMode::AM);
        QSignalSpy fertig(&zb, &ZeroBeatService::finished);
        QVERIFY(!zb.request(&s).isEmpty());
        QVERIFY(!zb.busy());
        QCOMPARE(fertig.count(), 0);
    }

    // Der ganze Weg: Ton einspeisen, die Skala wandert um die Ablage.
    void stelltDieSkala()
    {
        AppSettings::instance().setValue(QLatin1String(ZeroBeatService::kZeroBeatRitKey),
                                         QStringLiteral("False"));
        ZeroBeatService zb(nullptr);
        SliceModel s(0);
        s.setDspMode(DSPMode::DIGU);
        s.setFilter(100, 3000);
        s.setFrequency(14070000.0);
        const double vorher = s.frequency();
        QSignalSpy fertig(&zb, &ZeroBeatService::finished);
        QVERIFY(zb.request(&s).isEmpty());
        const QVector<float> v = ton(1485.0, 12000);
        zb.feedMonoForTest(v.constData(), int(v.size()));
        QCOMPARE(fertig.count(), 1);
        QVERIFY(fertig.at(0).at(1).toBool());
        const int delta = fertig.at(0).at(2).toInt();
        QVERIFY2(std::abs(delta - (-15)) <= 4, qPrintable(QString::number(delta)));
        QCOMPARE(s.frequency(), vorher + delta);
        QVERIFY(!zb.busy());
    }

    // Mit "Zero Beat -  RIT": Skala bleibt, RIT wandert und ist an.
    void stelltDieRit()
    {
        AppSettings::instance().setValue(QLatin1String(ZeroBeatService::kZeroBeatRitKey),
                                         QStringLiteral("True"));
        ZeroBeatService zb(nullptr);
        SliceModel s(0);
        s.setDspMode(DSPMode::DIGU);
        s.setFilter(100, 3000);
        s.setFrequency(14070000.0);
        const double vorher = s.frequency();
        const int ritVorher = s.ritHz();
        QSignalSpy fertig(&zb, &ZeroBeatService::finished);
        QVERIFY(zb.request(&s).isEmpty());
        const QVector<float> v = ton(1485.0, 12000);
        zb.feedMonoForTest(v.constData(), int(v.size()));
        QCOMPARE(fertig.count(), 1);
        const int delta = fertig.at(0).at(2).toInt();
        QCOMPARE(s.frequency(), vorher);
        QCOMPARE(s.ritHz(), ritVorher + delta);
        QVERIFY(s.ritEnabled());
        AppSettings::instance().setValue(QLatin1String(ZeroBeatService::kZeroBeatRitKey),
                                         QStringLiteral("False"));
    }
};

QTEST_MAIN(TstZeroBeat)
#include "tst_zero_beat.moc"
