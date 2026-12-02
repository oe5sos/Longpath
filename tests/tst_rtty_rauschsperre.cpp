// no-port-check: Longpath-eigener Pruefstand.
// =================================================================
// tests/tst_rtty_rauschsperre.cpp  (Longpath)
// =================================================================
//
// Rauschen schreibt nichts ins RTTY-Fenster -- ein Signal schon.
//
// Betreiber am 2026-12-01 an der Flex (80 m, 3,678100 MHz DIGL, RTTY-
// Knopf aktiv): bei „NO LOCK" und 2,6 dB lief fortlaufend Zeichensalat
// ins Textfeld. Zwei Ursachen uebereinander: die Empfindlichkeit stand
// ab Werk auf 0 (Schwelle 0,5 = alles durch), und Lock wie Zuversicht
// hingen an einer Momentaufnahme des Mark/Space-Verhaeltnisses, die bei
// Rauschen leicht ueber 3 dB springt.
//
// Gefahren wird das ganze Fenster mit seinem eigenen Dekoder: Audio
// hinein wie vom Abgriff, Text heraus, wie ihn der Betreiber sieht.
// Gesendet wird nichts.
//
// =================================================================
// Modification history (Longpath):
//   2026-12-01 — Original fuer Longpath von Martin Fischer (OE5SOS),
//                 KI-gestuetzt ueber Anthropic Claude (Claude Code).
// =================================================================

#include <QtTest/QtTest>

#include <QElapsedTimer>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSlider>
#include <QSignalSpy>

#include <cmath>
#include <random>
#include <vector>

#include "core/AppSettings.h"
#include "core/RttyDecoder.h"
#include "core/RttyTx.h"
#include "gui/RttyDecoderSensitivity.h"
#include "gui/applets/RttyDecoderApplet.h"
#include "models/RadioModel.h"

using namespace Longpath;

namespace {

constexpr double kRate = 48000.0;

/// RTTY-Ton wie vom eigenen Sender (Mark 2295, Space 2125 -- die
/// Vorgabe des Dekoders ohne Scheibe), Amplitude 0,5.
std::vector<float> rtty(const QString& text)
{
    RttyTxSource q(48000);
    q.vorbereitenToene(text, 2295, 2125, 45.45f);
    q.starten();
    std::vector<float> v(static_cast<size_t>(q.proben()), 0.0f);
    q.pullSamples(v.data(), int(v.size()));
    return v;
}

/// Weisses Rauschen dazu. `snrDb` bezieht sich auf 3 kHz Bandbreite:
/// Signalleistung 0,125 (Sinus 0,5), Rauschleistung in 3 kHz = s²/8.
void rauschen(std::vector<float>& v, double snrDb, unsigned saat)
{
    // Box-Muller von Hand (2026-12-02): std::normal_distribution rechnet
    // unter libstdc++ (Linux-CI) anders als unter libc++ (Mac) -- dieselbe
    // Saat gab zwei verschiedene Rauschfolgen, und ein Befund der CI war
    // am Mac nicht nachzustellen. mt19937 selbst ist genormt.
    std::mt19937 gen(saat);
    const double sigma = std::sqrt(1.0 / std::pow(10.0, snrDb / 10.0));
    const auto gleich = [&gen] { return (double(gen()) + 0.5) / 4294967296.0; };
    for (size_t i = 0; i < v.size(); i += 2) {
        const double r = sigma * std::sqrt(-2.0 * std::log(gleich()));
        const double w = 2.0 * M_PI * gleich();
        v[i] += static_cast<float>(r * std::cos(w));
        if (i + 1 < v.size()) { v[i + 1] += static_cast<float>(r * std::sin(w)); }
    }
}

std::vector<float> stereo(const std::vector<float>& mono)
{
    std::vector<float> s(mono.size() * 2);
    for (size_t i = 0; i < mono.size(); ++i) { s[2 * i] = s[2 * i + 1] = mono[i]; }
    return s;
}

/// Audio ins Fenster wie vom Abgriff, in 100-ms-Stuecken, und warten,
/// bis der Dekoder alles verarbeitet hat.
QString fahre(RttyDecoderApplet& a, const std::vector<float>& mono)
{
    RttyDecoder* d = a.decoderForTest();
    const std::vector<float> st = stereo(mono);
    const int stueck = 4800;
    for (size_t i = 0; i < mono.size(); i += stueck) {
        const int n = int(std::min<size_t>(stueck, mono.size() - i));
        d->feedAudio(st.data() + 2 * i, n);
        // Nie mehr als eine Viertelsekunde vorauslaufen: auf einem
        // langsamen CI-Laeufer lief der Ring (4 s) sonst ueber, der Dekoder
        // setzte zurueck und las an der Naht ein Zeichen Salat („V" vor dem
        // CQ, Linux-CI 01.12.) -- ein Fehler des Laufs, nicht des Dekoders.
        QElapsedTimer frist;
        frist.start();
        while (d->ausstehendeProben() >= 12000 && frist.elapsed() < 5000) { QTest::qWait(2); }
    }
    // Der Dekoder rechnet in 10-ms-Stuecken auf seinem Faden; die Zeichen
    // kommen ueber die Ereignisschleife. Erst warten, bis er alles hat,
    // dann einen Augenblick fuer die Ereignisse.
    QElapsedTimer frist;
    frist.start();
    // Unter einem 10-ms-Stueck (480 Proben) holt der Dekoder nichts ab --
    // darauf zu warten hiesse fuenf Sekunden je Lauf.
    while (d->ausstehendeProben() >= 480 && frist.elapsed() < 5000) { QTest::qWait(5); }
    QTest::qWait(200);
    return a.textAusgabeForTest()->toPlainText();
}

} // namespace

class TstRttyRauschsperre : public QObject
{
    Q_OBJECT

private slots:

    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
    }

    void init() { AppSettings::instance().clear(); }

    // ── Messung: wo liegen Rauschen und Signal? ─────────────────────
    //
    // Druckt die Zuversicht der Zeichen fuer Rauschen allein und fuer
    // RTTY bei 0/3/6/10 dB. Die Vorgabe der Empfindlichkeit steht
    // zwischen den beiden -- hier abzulesen, nicht geschaetzt.
    void messung()
    {
        for (double snr : {-99.0, 0.0, 3.0, 6.0, 10.0}) {
            std::vector<float> v = snr < -50 ? std::vector<float>(size_t(kRate * 12), 0.0f)
                                             : rtty(QStringLiteral("RYRYRY CQ TEST DE DL1ABC DL1ABC K "
                                                                   "OE5SOS DE DL1ABC 599 014 014 K "));
            rauschen(v, snr < -50 ? 6.0 : snr, 7);
            RttyDecoder d;
            d.start();
            QSignalSpy zeichen(&d, &RttyDecoder::textDecoded);
            QSignalSpy stats(&d, &RttyDecoder::statsUpdated);
            // Stueckweise: der Ring des Dekoders fasst vier Sekunden.
            const std::vector<float> st = stereo(v);
            for (size_t i = 0; i < v.size(); i += 4800) {
                d.feedAudio(st.data() + 2 * i, int(std::min<size_t>(4800, v.size() - i)));
                QElapsedTimer frist;
                frist.start();
                while (d.ausstehendeProben() >= 12000 && frist.elapsed() < 5000) { QTest::qWait(2); }
            }
            QTest::qWait(1500);
            d.stop();
            std::vector<float> conf;
            QString text;
            for (const auto& z : zeichen) {
                text += z.at(0).toString();
                conf.push_back(z.at(1).toFloat());
            }
            std::sort(conf.begin(), conf.end());
            float maxSnr = -99.0f;
            for (const auto& s : stats) { maxSnr = std::max(maxSnr, s.at(2).toFloat()); }
            const auto q = [&conf](double p) {
                return conf.empty() ? 0.0f : conf.at(size_t(p * double(conf.size() - 1)));
            };
            qInfo().noquote() << (snr < -50 ? QStringLiteral("Rauschen")
                                            : QStringLiteral("RTTY %1 dB").arg(snr))
                              << "Zeichen" << conf.size()
                              << "conf min" << q(0.0) << "p10" << q(0.1) << "p50" << q(0.5)
                              << "p90" << q(0.9) << "max" << q(1.0)
                              << "max-SNR" << maxSnr << "Text:" << text.simplified().left(70);
        }
    }

    // ── Rauschen allein: das Textfeld bleibt leer ───────────────────
    //
    // Gegenprobe (alte Fassung): Empfindlichkeit 0 und die Momentaufnahme
    // -- dort steht nach 30 s Rauschen Zeichensalat im Feld, genau wie am
    // Geraet.
    void rauschenBleibtStumm()
    {
        RadioModel radio;
        RttyDecoderApplet a(&radio);
        for (unsigned saat : {1u, 2u, 3u}) {
            std::vector<float> v(size_t(kRate * 10), 0.0f);
            rauschen(v, 6.0, saat);
            fahre(a, v);
        }
        const QString t = a.textAusgabeForTest()->toPlainText();
        QVERIFY2(t.trimmed().isEmpty(),
                 qPrintable(QStringLiteral("Rauschen schreibt ins Feld: »%1«").arg(t.left(80))));
    }

    // ── RTTY bei 6 dB: der Text kommt vollstaendig ──────────────────
    //
    // Mit Rauschen davor und danach, wie am Band. Der Anfang darf nicht
    // fehlen -- das haelt der Vorlauf.
    void signalBei6dBKommtVollstaendig()
    {
        RadioModel radio;
        RttyDecoderApplet a(&radio);
        const QString botschaft = QStringLiteral("CQ TEST DE DL1ABC DL1ABC K");
        std::vector<float> v(size_t(kRate * 1.5), 0.0f);
        // Ohne CR LF davor: das erste Zeichen ist schon „C" -- der Anfang
        // darf trotz Sperre nicht fehlen.
        const std::vector<float> sig = rtty(botschaft + QStringLiteral(" "));
        v.insert(v.end(), sig.begin(), sig.end());
        v.insert(v.end(), size_t(kRate * 1.5), 0.0f);
        rauschen(v, 6.0, 11);
        const QString t = fahre(a, v).simplified();
        qInfo().noquote() << "im Feld:" << t;
        QVERIFY2(t.startsWith(botschaft),
                 qPrintable(QStringLiteral("erwartet »%1«, im Feld: »%2«").arg(botschaft, t)));
        // Und hinterher kein Salat: hoechstens ein Zeichen, solange das
        // geglaettete Mass abklingt.
        QVERIFY2(t.size() <= botschaft.size() + 2,
                 qPrintable(QStringLiteral("Salat nach dem Durchgang: »%1«").arg(t)));
    }

    // ── Schwaches Signal (0 dB): der Anfang bleibt dran ─────────────
    //
    // Gemessen: auch hier ist schon das erste Zeichen ueber der Schwelle
    // -- darum gibt es keinen Vorlauf, der nur Rauschen nachreichen wuerde.
    void schwachesSignalBehaeltDenAnfang()
    {
        RadioModel radio;
        RttyDecoderApplet a(&radio);
        const QString botschaft = QStringLiteral("CQ TEST DE DL1ABC DL1ABC K");
        std::vector<float> v(size_t(kRate * 1.5), 0.0f);
        const std::vector<float> sig = rtty(botschaft + QStringLiteral(" "));
        v.insert(v.end(), sig.begin(), sig.end());
        v.insert(v.end(), size_t(kRate * 1.5), 0.0f);
        rauschen(v, 0.0, 12);
        const QString t = fahre(a, v).simplified();
        qInfo().noquote() << "0 dB, im Feld:" << t;
        QVERIFY2(t.startsWith(QStringLiteral("CQ TEST DE DL1ABC")),
                 qPrintable(QStringLiteral("Anfang fehlt oder Salat davor: »%1«").arg(t)));
    }

    // ── Ziffern bleiben Ziffern (2026-12-02) ────────────────────────
    //
    // Seit 2026-12-02 gilt ein FIGS nur mit Lock ueber das ganze Zeichen
    // (Linux-CI sah „:1 TEST" -- das Rauschen am Uebergang hatte ein FIGS
    // ergeben; nachgestellt in zwanzigSaaten, Saat 110). Ein echtes FIGS
    // am Anfang eines Durchgangs muss trotzdem gelten. Und „001" nach dem
    // Leerzeichen braucht ein neues FIGS vom Sender, weil der Empfaenger
    // nach dem Leerzeichen wieder in Buchstaben steht.
    //
    // Gegenprobe (alte Fassung): »599 PPQ TEST«.
    void echteZiffernAmAnfangBleiben()
    {
        for (unsigned saat : {41u, 42u, 43u}) {
            RadioModel radio;
            RttyDecoderApplet a(&radio);
            std::vector<float> v(size_t(kRate * 1.5), 0.0f);
            const std::vector<float> sig = rtty(QStringLiteral("599 001 TEST "));
            v.insert(v.end(), sig.begin(), sig.end());
            v.insert(v.end(), size_t(kRate * 1.5), 0.0f);
            rauschen(v, 6.0, saat);
            const QString t = fahre(a, v).simplified();
            qInfo().noquote() << "Saat" << saat << "im Feld:" << t;
            QVERIFY2(t.startsWith(QStringLiteral("599 001 TEST")),
                     qPrintable(QStringLiteral("Saat %1: »%2«").arg(saat).arg(t)));
        }
    }

    // ── Die Vorgabe ist an und wird gespeichert ─────────────────────
    void dieVorgabeIstAnUndWirdGespeichert()
    {
        QVERIFY2(rttyConfThresholdFor(kRttySensitivityDefault) > 0.55f,
                 "die Vorgabe laesst Rauschen durch (<= 0,55 gemessen)");
        QVERIFY2(rttyConfThresholdFor(kRttySensitivityDefault) < 0.62f,
                 "die Vorgabe schneidet RTTY bei 0 dB (>= 0,58, Mittel 0,66)");
        {
            RadioModel radio;
            RttyDecoderApplet a(&radio);
            auto* regler = a.findChild<QSlider*>();
            QVERIFY(regler);
            QCOMPARE(regler->value(), kRttySensitivityDefault);
            regler->setValue(40);
        }
        RadioModel radio;
        RttyDecoderApplet b(&radio);
        QCOMPARE(b.findChild<QSlider*>()->value(), 40);
    }

    // 0 schaltet die Sperre ab -- dann kommt alles, wie bisher.
    void nullSchaltetDieSperreAb()
    {
        RadioModel radio;
        RttyDecoderApplet a(&radio);
        a.findChild<QSlider*>()->setValue(0);
        std::vector<float> v(size_t(kRate * 10), 0.0f);
        rauschen(v, 6.0, 4);
        QVERIFY(!fahre(a, v).trimmed().isEmpty());
    }

    // ── Zwanzig Rauschsaaten (2026-12-01) ───────────────────────────
    //
    // Linux-CI sah „VCQ TEST …": std::normal_distribution liefert unter
    // libstdc++ andere Zahlen als unter libc++, also eine andere
    // Rauschfolge -- und bei der kam ein Zeichen am Uebergang durch.
    // Eine Saat auf einer Plattform belegt nichts; zwanzig auf beiden
    // schon eher.
    void zwanzigSaaten_data()
    {
        QTest::addColumn<double>("snr");
        QTest::newRow("6 dB") << 6.0;
        QTest::newRow("3 dB") << 3.0;
    }

    void zwanzigSaaten()
    {
        QFETCH(double, snr);
        const QString botschaft = QStringLiteral("CQ TEST DE DL1ABC DL1ABC K");
        int salatDavor = 0, salatDanach = 0, fehlt = 0;
        QStringList proben;
        RadioModel radio;
        RttyDecoderApplet a(&radio);
        QPushButton* leeren = nullptr;
        for (QPushButton* b : a.findChildren<QPushButton*>()) {
            if (b->text() == QStringLiteral("Leeren")) { leeren = b; }
        }
        QVERIFY(leeren);
        for (unsigned saat = 101; saat <= 120; ++saat) {
            leeren->click();
            std::vector<float> v(size_t(kRate * 1.5), 0.0f);
            const std::vector<float> sig = rtty(botschaft + QStringLiteral(" "));
            v.insert(v.end(), sig.begin(), sig.end());
            v.insert(v.end(), size_t(kRate * 1.5), 0.0f);
            rauschen(v, snr, saat);
            const QString t = fahre(a, v).simplified();
            const int wo = t.indexOf(botschaft);
            if (wo < 0) { ++fehlt; proben << QStringLiteral("%1:»%2«").arg(saat).arg(t); continue; }
            if (wo > 0) { ++salatDavor; proben << QStringLiteral("%1:»%2«").arg(saat).arg(t); }
            if (t.size() > wo + botschaft.size() + 2) { ++salatDanach; proben << QStringLiteral("%1:»%2«").arg(saat).arg(t); }
        }
        qInfo().noquote() << snr << "dB: fehlt" << fehlt << "Salat davor" << salatDavor
                          << "danach" << salatDanach << proben.join(QStringLiteral(" | "));
        QCOMPARE(fehlt, 0);
        QCOMPARE(salatDavor, 0);
        QCOMPARE(salatDanach, 0);
    }

    void zwanzigSaatenNurRauschen()
    {
        int laut = 0;
        QStringList proben;
        RadioModel radio;
        RttyDecoderApplet a(&radio);
        QPushButton* leeren = nullptr;
        for (QPushButton* b : a.findChildren<QPushButton*>()) {
            if (b->text() == QStringLiteral("Leeren")) { leeren = b; }
        }
        QVERIFY(leeren);
        for (unsigned saat = 201; saat <= 220; ++saat) {
            leeren->click();
            std::vector<float> v(size_t(kRate * 6), 0.0f);
            rauschen(v, 6.0, saat);
            const QString t = fahre(a, v).trimmed();
            if (!t.isEmpty()) { ++laut; proben << QStringLiteral("%1:»%2«").arg(saat).arg(t); }
        }
        qInfo().noquote() << "nur Rauschen: Saaten mit Text" << laut << proben.join(QStringLiteral(" | "));
        QCOMPARE(laut, 0);
    }
};

QTEST_MAIN(TstRttyRauschsperre)
#include "tst_rtty_rauschsperre.moc"
