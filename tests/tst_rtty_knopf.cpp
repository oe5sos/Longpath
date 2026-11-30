// no-port-check: Longpath-eigener Pruefstand.
// =================================================================
// tests/tst_rtty_knopf.cpp  (Longpath)
// =================================================================
//
// RTTY in einem Griff -- und am Flex auch wirklich auf dem Weg.
//
// Betreiber: „FT4, FT8 und RTTY als Digital zusammenfassen". FT8 und
// FT4 haben ihren Griff seit #294. RTTY lag seit #257/#260/#268 fertig
// im Baum (Dekoder, Sender, Fenster) und war von der Leiste aus nicht
// zu erreichen: DIGL warf der FT8-Griff sofort auf DIGU zurueck, und
// dort gibt es das RTTY-Fenster nicht.
//
// Gefahren wird die BEDIENUNG: die Pille wird gedrueckt, nicht
// aufRttyStellen() gerufen -- sonst prueft der Lauf nur die Haelfte
// hinter dem Signal (dieselbe Lehre wie tst_digi_in_einem_griff).
//
// Dazu drei Befunde von unterwegs:
//
//   * Polaritaet. In DIGL ist Mark (die hoehere Sendefrequenz) der
//     TIEFERE Ton. Dekoder und Sender nahmen 2295 als Mark -- beide
//     gleich verkehrt, darum las der Rundlauf sich selbst und kein
//     fremdes Signal.
//   * Durchlass. Eine Mark-Aenderung setzte das Filter ohne Vorzeichen,
//     in DIGL also ins obere Seitenband.
//   * Flex. Die Sendepumpe holte FT8, Ansage oder Mikrofon -- RTTY nie;
//     der Sender wurde an der Flex nicht angelegt, und das Fenster
//     verlangte den Mikrofon-Router, den die Flex nicht hat.
//
// Gesendet wird hier nichts: kein Funkgeraet, die Quelle wird nur
// abgefragt.
//
// =================================================================
// Modification history (Longpath):
//   2026-11-30 — Original fuer Longpath von Martin Fischer (OE5SOS),
//                 KI-gestuetzt ueber Anthropic Claude (Claude Code).
// =================================================================

#include <QtTest/QtTest>

#include <QLabel>
#include <QLineEdit>
#include <QPushButton>

#include <cmath>
#include <vector>

#include "core/RttyTx.h"
#include "core/MoxController.h"
#include "gui/MainWindow.h"
#include "gui/applets/AppletVisibilityController.h"
#include "gui/applets/RttyDecoderApplet.h"
#include "gui/widgets/CommandBar.h"
#include "models/RadioModel.h"
#include "models/SliceModel.h"

using namespace Longpath;

namespace {

QPushButton* knopf(MainWindow& mw, const QString& text)
{
    CommandBar* leiste = mw.commandBarForTest();
    if (!leiste) { return nullptr; }
    for (QPushButton* b : leiste->findChildren<QPushButton*>()) {
        if (b->text() == text) { return b; }
    }
    return nullptr;
}

SliceModel* scheibe(MainWindow& mw)
{
    RadioModel* rm = mw.radioModelForTest();
    if (!rm) { return nullptr; }
    if (SliceModel* s = rm->activeSlice()) { return s; }
    const int id = rm->addSlice();
    rm->setActiveSlice(id);
    return rm->activeSlice();
}

/// Leistung eines Tons in einem Stueck (Goertzel).
double ton(const float* p, int n, double hz, double rate = 48000.0)
{
    const double k = 2.0 * std::cos(2.0 * M_PI * hz / rate);
    double s1 = 0.0;
    double s2 = 0.0;
    for (int i = 0; i < n; ++i) {
        const double s0 = p[i] + k * s1 - s2;
        s2 = s1;
        s1 = s0;
    }
    return s1 * s1 + s2 * s2 - k * s1 * s2;
}

QLabel* markLabel(RttyDecoderApplet& a)
{
    for (QLabel* l : a.findChildren<QLabel*>()) {
        if (l->text().startsWith(QStringLiteral("Mark"))) { return l; }
    }
    return nullptr;
}

} // namespace

class TstRttyKnopf : public QObject
{
    Q_OBJECT

private slots:

    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
    }

    // ── Der Knopf steht bei FT8/FT4/FT2 ─────────────────────────────
    void derKnopfStehtNebenFt8()
    {
        MainWindow mw;
        CommandBar* leiste = mw.commandBarForTest();
        QVERIFY2(leiste, "keine Kommandoleiste");
        const QStringList digi = leiste->pillsIn(QStringLiteral("Digi"));
        QVERIFY2(digi.contains(QStringLiteral("FT8")), qPrintable(digi.join(',')));
        QVERIFY2(digi.contains(QStringLiteral("RTTY")),
                 qPrintable(QStringLiteral("keine RTTY-Pille in der Digi-Zeile: ")
                            + digi.join(',')));
        // Dieselbe Pille wie die anderen: gleiche Hoehe, gleiche Schrift.
        QPushButton* ft8  = knopf(mw, QStringLiteral("FT8"));
        QPushButton* rtty = knopf(mw, QStringLiteral("RTTY"));
        QVERIFY(ft8 && rtty);
        QCOMPARE(rtty->font().pointSizeF(), ft8->font().pointSizeF());
        QCOMPARE(rtty->styleSheet(), ft8->styleSheet());
        QCOMPARE(rtty->isCheckable(), ft8->isCheckable());
        QCOMPARE(rtty->parentWidget(), ft8->parentWidget());
    }

    // ── Ein Druck: DIGL, Durchlass, Fenster ─────────────────────────
    //
    // Gegenprobe (alte Fassung): die Pille gibt es nicht -- der Lauf
    // faellt am ersten QVERIFY2. Mit der Pille, aber ohne die
    // Verdrahtung im Hauptfenster, bleibt die Scheibe in USB.
    void einDruckStelltRttyHer()
    {
        MainWindow mw;
        SliceModel* s = scheibe(mw);
        QVERIFY2(s, "keine aktive Scheibe");
        auto* vis = mw.appletVisibilityForTest();
        QVERIFY(vis);

        s->setDspMode(DSPMode::USB);
        s->setFrequency(14'085'000.0);
        s->setFilterLow(100);
        s->setFilterHigh(2800);
        QVERIFY(!vis->isAvailable(QStringLiteral("RttyDecoder")));

        QPushButton* rtty = knopf(mw, QStringLiteral("RTTY"));
        QVERIFY2(rtty, "kein RTTY-Knopf in der Leiste");
        rtty->click();

        QCOMPARE(s->dspMode(), DSPMode::DIGL);
        // Die Skala bleibt: RTTY hat keine Anrufstelle.
        QCOMPARE(qint64(s->frequency()), qint64(14'085'000));
        // Durchlass um beide Toene (2125/2295) je 100 Hz, LSB negativ.
        QCOMPARE(s->filterLow(),  -2395);
        QCOMPARE(s->filterHigh(), -2025);
        QVERIFY2(vis->isEffectivelyVisible(QStringLiteral("RttyDecoder")),
                 "das RTTY-Fenster ist nicht aufgegangen");
        // Kein zweites Dekoderfenster daneben: FT8 lebt in DIGU.
        QVERIFY2(!vis->isAvailable(QStringLiteral("Ft8Decoder")),
                 "FT8-Fenster in DIGL verfuegbar -- ein Bandwechsel risse "
                 "RTTY auf FT8 um");
        // Die Lampe sagt RTTY.
        QCOMPARE(mw.commandBarForTest()->activePill(QStringLiteral("Digi")),
                 QStringLiteral("RTTY"));
    }

    // ── Zurueck auf FT8 oder SSB: das Fenster geht ──────────────────
    void zurueckAufFt8OderSsbNimmtDasFensterWeg()
    {
        MainWindow mw;
        SliceModel* s = scheibe(mw);
        QVERIFY(s);
        auto* vis = mw.appletVisibilityForTest();
        QVERIFY(vis);
        s->setFrequency(14'085'000.0);

        QPushButton* rtty = knopf(mw, QStringLiteral("RTTY"));
        QPushButton* ft8  = knopf(mw, QStringLiteral("FT8"));
        QVERIFY(rtty && ft8);

        rtty->click();
        QVERIFY(vis->isEffectivelyVisible(QStringLiteral("RttyDecoder")));

        ft8->click();
        QCOMPARE(s->dspMode(), DSPMode::DIGU);
        QVERIFY2(!vis->isAvailable(QStringLiteral("RttyDecoder")),
                 "RTTY-Fenster bleibt nach FT8 stehen");
        QCOMPARE(mw.commandBarForTest()->activePill(QStringLiteral("Digi")),
                 QStringLiteral("FT8"));

        rtty->click();
        QCOMPARE(s->dspMode(), DSPMode::DIGL);
        mw.commandBarForTest()->waehleBetriebsartForTest(DSPMode::USB);
        QCOMPARE(s->dspMode(), DSPMode::USB);
        QVERIFY2(!vis->isAvailable(QStringLiteral("RttyDecoder")),
                 "RTTY-Fenster bleibt nach SSB stehen");
        QVERIFY(mw.commandBarForTest()->activePill(QStringLiteral("Digi")).isEmpty());
    }

    // ── DIGL in der Modusreihe ist dasselbe wie die Pille ───────────
    //
    // Gegenprobe: vorher warf DIGL aufDigiStellen() auf DIGU zurueck.
    void diglImMenueIstRtty()
    {
        MainWindow mw;
        SliceModel* s = scheibe(mw);
        QVERIFY(s);
        s->setDspMode(DSPMode::USB);
        s->setFrequency(7'040'000.0);

        mw.commandBarForTest()->waehleBetriebsartForTest(DSPMode::DIGL);

        QCOMPARE(s->dspMode(), DSPMode::DIGL);
        QCOMPARE(qint64(s->frequency()), qint64(7'040'000));
        QCOMPARE(s->filterLow(),  -2395);
        QCOMPARE(s->filterHigh(), -2025);
        QVERIFY(mw.appletVisibilityForTest()->isEffectivelyVisible(
            QStringLiteral("RttyDecoder")));
    }

    // ── Ein Bandwechsel behaelt RTTY ────────────────────────────────
    void bandwechselBehaeltRtty()
    {
        MainWindow mw;
        SliceModel* s = scheibe(mw);
        QVERIFY(s);
        s->setFrequency(14'085'000.0);
        knopf(mw, QStringLiteral("RTTY"))->click();
        QCOMPARE(s->dspMode(), DSPMode::DIGL);

        mw.bandUmschalten(Band::Band40m);
        SliceModel* danach = mw.radioModelForTest()->activeSlice();
        QVERIFY(danach);
        QCOMPARE(danach->dspMode(), DSPMode::DIGL);
        QVERIFY(mw.appletVisibilityForTest()->isEffectivelyVisible(
            QStringLiteral("RttyDecoder")));
    }

    // ── Mark ist in DIGL der tiefere Ton ────────────────────────────
    //
    // Gegenprobe (alte Fassung): die Anzeige sagt „Mark 2295 Hz", der
    // Dekoder sucht Mark bei 2295 -- in LSB ist das Space.
    void diglLegtMarkAufDenTieferenTon()
    {
        MainWindow mw;
        SliceModel* s = scheibe(mw);
        QVERIFY(s);
        s->setFrequency(14'085'000.0);
        knopf(mw, QStringLiteral("RTTY"))->click();

        RttyDecoderApplet* a = mw.rttyAppletForTest();
        QVERIFY(a);
        QLabel* l = markLabel(*a);
        QVERIFY2(l, "keine Mark-Anzeige im RTTY-Fenster");
        QVERIFY2(l->text().startsWith(QStringLiteral("Mark 2125")),
                 qPrintable(l->text()));

        // Und im oberen Seitenband wie bisher.
        s->setDspMode(DSPMode::DIGU);
        QVERIFY2(l->text().startsWith(QStringLiteral("Mark 2295")),
                 qPrintable(l->text()));
    }

    // ── Gesendet wird normgerecht: in DIGL ist das Startbit 2295 ────
    //
    // Gegenprobe: vorher lag Space bei 2125, das Startbit also beim
    // tieferen Ton -- umgepolt fuer jede Gegenstation.
    void derSenderPoltInDiglRichtig()
    {
        RadioModel radio;
        radio.installRttyTxForTest();
        const int id = radio.addSlice();
        radio.setActiveSlice(id);
        SliceModel* s = radio.activeSlice();
        QVERIFY(s);
        s->setFrequency(14'085'000.0);
        s->setDspMode(DSPMode::DIGL);

        RttyDecoderApplet applet(&radio);
        applet.setSlice(s);
        applet.textFeldForTest()->setText(QStringLiteral("RYRY"));
        applet.sendButtonForTest()->click();

        RttyTxSource* q = radio.rttyTxSource();
        QVERIFY(q);
        QVERIFY2(q->proben() > 0, "kein Ton vorbereitet");

        // Das erste Bit ist das Startbit (Space), 22 ms bei 45,45 Bd.
        // Gezogen wird OHNE dass ein Geraet laeuft -- die Quelle gibt,
        // was sie hat, ob getastet ist oder nicht (laeuft nach starten()).
        std::vector<float> p(900, 0.0f);
        const bool lief = q->laeuft();
        if (!lief) { q->starten(); }
        q->pullSamples(p.data(), int(p.size()));
        const double bei2295 = ton(p.data(), int(p.size()), 2295.0);
        const double bei2125 = ton(p.data(), int(p.size()), 2125.0);
        QVERIFY2(bei2295 > 10.0 * bei2125,
                 qPrintable(QStringLiteral("Startbit nicht bei 2295 Hz: %1 gegen %2")
                                .arg(bei2295).arg(bei2125)));
        applet.sendeEndeForTest();
    }

    // ── Der Durchlass folgt Mark/Shift und dem Seitenband ───────────
    //
    // Die Regel selbst (ohne Fenster): DIGL negativ, DIGU positiv,
    // sonst keiner. Gegenprobe (alte Formel in RadioModel): 2110..2480
    // in JEDER Betriebsart -- in DIGL das obere Seitenband.
    void derDurchlassHatDasVorzeichenDesSeitenbands()
    {
        using P = std::pair<int, int>;
        QCOMPARE(SliceModel::rttyDurchlass(DSPMode::DIGL, 2295, 170), P(-2395, -2025));
        QCOMPARE(SliceModel::rttyDurchlass(DSPMode::DIGU, 2295, 170), P(2025, 2395));
        QCOMPARE(SliceModel::rttyDurchlass(DSPMode::USB,  2295, 170), P(0, 0));
        QCOMPARE(SliceModel::rttyDurchlass(DSPMode::DIGL, 2300, 425), P(-2400, -1775));
        const SliceModel::RttyToene l = SliceModel::rttyToene(DSPMode::DIGL, 2295, 170);
        const SliceModel::RttyToene u = SliceModel::rttyToene(DSPMode::DIGU, 2295, 170);
        QCOMPARE(l.markHz, 2125);
        QCOMPARE(l.spaceHz, 2295);
        QCOMPARE(u.markHz, 2295);
        QCOMPARE(u.spaceHz, 2125);
    }

    // Und am Knopf: eine geaenderte Mark-Einstellung zieht der Griff mit.
    void derGriffNimmtDieEingestellteMark()
    {
        MainWindow mw;
        SliceModel* s = scheibe(mw);
        QVERIFY(s);
        s->setFrequency(14'085'000.0);
        s->setRttyMarkHz(2300);
        s->setRttyShiftHz(425);
        knopf(mw, QStringLiteral("RTTY"))->click();
        QCOMPARE(s->dspMode(), DSPMode::DIGL);
        QCOMPARE(s->filterLow(),  -2400);
        QCOMPARE(s->filterHigh(), -1775);
        // Zuruecksetzen: die Scheibe wird im Profil dieses Laufs gemerkt.
        s->setRttyMarkHz(2295);
        s->setRttyShiftHz(170);
    }

    // ── Flex: die Pumpe holt RTTY, nicht das Mikrofon ───────────────
    //
    // Gegenprobe: ohne den RTTY-Zweig in flexSendetonHolen() kommt bei
    // laufendem RTTY die Quelle „Mikrofon" zurueck.
    void flexPumpeHoltRtty()
    {
        RttyTxSource rtty(48000);
        QVERIFY(rtty.vorbereitenToene(QStringLiteral("CQ"), 2125, 2295));
        rtty.starten();

        std::vector<float> p(960, 0.0f);
        const MainWindow::FlexSendeton t = MainWindow::flexSendetonHolen(
            nullptr, &rtty, nullptr, nullptr, p.data(), int(p.size()));
        QVERIFY2(t.quelle == MainWindow::FlexSendeQuelle::Rtty,
                 "laufendes RTTY, aber die Pumpe nimmt eine andere Quelle");
        QCOMPARE(t.proben, int(p.size()));
        QVERIFY2(t.datenSignal(), "RTTY ginge durch den Kanalzug");

        float spitze = 0.0f;
        for (float v : p) { spitze = std::max(spitze, std::fabs(v)); }
        QVERIFY(spitze > 0.4f);
        // Nach dem Faktor dieselbe Spitze wie FT8: −3 dBFS.
        const float f = MainWindow::flexDatenFaktor(MainWindow::FlexSendeQuelle::Rtty);
        QVERIFY2(std::fabs(spitze * f - 0.707f) < 0.02f,
                 qPrintable(QString::number(spitze * f)));

        // Ohne laufende Quelle und ohne Tonmaschine: nichts.
        rtty.abbrechen();
        const MainWindow::FlexSendeton leer = MainWindow::flexSendetonHolen(
            nullptr, &rtty, nullptr, nullptr, p.data(), int(p.size()));
        QCOMPARE(leer.proben, 0);
        QVERIFY(leer.quelle == MainWindow::FlexSendeQuelle::Mikrofon);
    }

    // ── Flex: der Sender steht bereit, ohne Mikrofon-Router ─────────
    //
    // Genau der Zustand an der Flex: kein WDSP-Aufbau, also kein
    // Router. Gegenprobe: vorher gab es die Quelle dort nicht, und das
    // Fenster verlangte den Router -- „no transmit path".
    void flexOhneRouterKannSenden()
    {
        RadioModel radio;
        QVERIFY2(!radio.micRouter(), "Ausgangslage: Flex hat keinen Router");
        radio.stelleRttySenderBereit();
        QVERIFY2(radio.rttyTxSource(), "kein RTTY-Sender nach dem Bereitstellen");

        const int id = radio.addSlice();
        radio.setActiveSlice(id);
        SliceModel* s = radio.activeSlice();
        QVERIFY(s);
        s->setFrequency(14'085'000.0);
        s->setDspMode(DSPMode::DIGL);

        RttyDecoderApplet applet(&radio);
        applet.setSlice(s);
        applet.textFeldForTest()->setText(QStringLiteral("CQ"));
        applet.sendButtonForTest()->click();

        const QString st = applet.sendeStatusForTest()->text();
        QVERIFY2(!st.contains(QStringLiteral("no transmit path")), qPrintable(st));
        QVERIFY2(radio.rttyTxSource()->proben() > 0, qPrintable(st));
        applet.sendeEndeForTest();
        QVERIFY(!applet.sendetGerade());
    }
};

QTEST_MAIN(TstRttyKnopf)
#include "tst_rtty_knopf.moc"
