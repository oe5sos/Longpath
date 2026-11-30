// no-port-check: Longpath-eigener Pruefstand.
// =================================================================
// tests/tst_rtty_contest.cpp  (Longpath)
// =================================================================
//
// RTTY-Contestbetrieb im RTTY-Fenster, nach N1MM (Stufe 3).
//
// Betreiber: „Makros F1–F12 im RTTY-Applet wie bei N1MM, Rufzeichen per
// Klick im Dekodertext ins Log bzw. in die Eingabezeile". Gefahren wird
// die BEDIENUNG: Knoepfe werden gedrueckt, Klicks gehen als Mausereignis
// an den Empfangstext, die F-Tasten durch den Verteiler.
//
// Gesendet wird nichts: kein Funkgeraet. Wo die Tastenweiche ein
// „verbundenes" Geraet verlangt, steht eine Null-Verbindung, die jeden
// Befehl verschluckt.
//
// =================================================================
// Modification history (Longpath):
//   2026-11-30 — Original fuer Longpath von Martin Fischer (OE5SOS),
//                 KI-gestuetzt ueber Anthropic Claude (Claude Code).
// =================================================================

#include <QtTest/QtTest>

#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSignalSpy>
#include <QTextCursor>

#include "core/AppSettings.h"
#include "core/RadioConnection.h"
#include "core/RttyMakros.h"
#include "core/RttyTx.h"
#include "core/audio/VoiceKeyerPlayer.h"
#include "gui/MainWindow.h"
#include "gui/applets/RttyDecoderApplet.h"
#include "gui/hotkeys/HotKeyDispatcher.h"
#include "gui/widgets/CommandBar.h"
#include "models/LogEntry.h"
#include "models/RadioModel.h"
#include "models/SliceModel.h"

using namespace Longpath;

namespace {

// Eine Verbindung, die „verbunden" sagt und jeden Befehl verschluckt --
// nur damit die Tastenweiche sendende Tasten ueberhaupt annimmt.
class NullVerbindung : public RadioConnection {
public:
    NullVerbindung() : RadioConnection() {}
    void init() override {}
    void connectToRadio(const Longpath::RadioInfo&) override {}
    void disconnect() override {}
    void setReceiverFrequency(int, quint64) override {}
    void setTxFrequency(quint64) override {}
    void setActiveReceiverCount(int) override {}
    void setSampleRate(int) override {}
    void setAttenuator(int) override {}
    void setPreamp(bool) override {}
    void setTxDrive(int) override {}
    void setMox(bool) override {}
    void setAntennaRouting(AntennaRouting) override {}
    void sendTxIq(const float*, int) override {}
    void setTrxRelay(bool) override {}
    void setMicBoost(bool) override {}
    void setLineIn(bool) override {}
    void setMicTipRing(bool) override {}
    void setMicBias(bool) override {}
    void setLineInGain(int) override {}
    void setUserDigOut(quint8) override {}
    void setPuresignalRun(bool) override {}
    void setMicPTTDisabled(bool) override {}
    void setMicXlr(bool) override {}
    void setWatchdogEnabled(bool) override {}
    using RadioConnection::setState;
};

/// Ein Wort im Empfangstext anklicken -- als Mausereignis am Viewport,
/// so wie ein Mensch es tut.
bool klickeWort(QPlainTextEdit* feld, const QString& wort, Qt::KeyboardModifiers mods = {})
{
    const int at = feld->toPlainText().indexOf(wort);
    if (at < 0) { return false; }
    QTextCursor c(feld->document());
    c.setPosition(at + 1);   // mitten ins Wort
    const QPoint p = feld->cursorRect(c).center();
    QWidget* vp = feld->viewport();
    QMouseEvent runter(QEvent::MouseButtonPress, QPointF(p), vp->mapToGlobal(QPointF(p)),
                       Qt::LeftButton, Qt::LeftButton, mods);
    QMouseEvent rauf(QEvent::MouseButtonRelease, QPointF(p), vp->mapToGlobal(QPointF(p)),
                     Qt::LeftButton, Qt::NoButton, mods);
    QCoreApplication::sendEvent(vp, &runter);
    QCoreApplication::sendEvent(vp, &rauf);
    return true;
}

SliceModel* rttyScheibe(RadioModel& radio)
{
    const int id = radio.addSlice();
    radio.setActiveSlice(id);
    SliceModel* s = radio.activeSlice();
    if (s) {
        s->setFrequency(14'085'000.0);
        s->setDspMode(DSPMode::DIGL);
    }
    return s;
}

QPushButton* knopf(MainWindow& mw, const QString& text)
{
    for (QPushButton* b : mw.commandBarForTest()->findChildren<QPushButton*>()) {
        if (b->text() == text) { return b; }
    }
    return nullptr;
}

QString extra(const LogEntry& e, const QString& name)
{
    for (const auto& kv : e.extras) {
        if (kv.first == name) { return kv.second; }
    }
    return {};
}

} // namespace

class TstRttyContest : public QObject
{
    Q_OBJECT

private slots:

    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
    }

    void init()
    {
        AppSettings::instance().clear();
        AppSettings::instance().setValue(QStringLiteral("StationCallsign"),
                                         QStringLiteral("OE5SOS"));
    }

    // ── Die Platzhalter ─────────────────────────────────────────────
    void platzhalterWieN1mm()
    {
        RttyMakroWerte w;
        w.meinRufzeichen = QStringLiteral("oe5sos");
        w.rufzeichen     = QStringLiteral("DL1ABC");
        w.exchange       = QStringLiteral("#");
        w.nummer         = 7;

        RttyMakroErgebnis e = RttyMakros::ersetze(
            QStringLiteral("{TX}{call} {SENTRST} {EXCH} {EXCH} {Call}{RX}"), w);
        QCOMPARE(e.text, QStringLiteral("DL1ABC 599 007 007 DL1ABC"));
        QVERIFY(!e.loggen);

        e = RttyMakros::ersetze(QStringLiteral("TU {MYCALL} TEST {LOG}"), w);
        QCOMPARE(e.text, QStringLiteral("TU OE5SOS TEST"));
        QVERIFY2(e.loggen, "{LOG} nicht erkannt");

        // {MYCALL} darf nicht als {CALL} enden.
        e = RttyMakros::ersetze(QStringLiteral("{MYCALL}"), w);
        QCOMPARE(e.text, QStringLiteral("OE5SOS"));

        // Ohne Call keine doppelte Luecke.
        w.rufzeichen.clear();
        e = RttyMakros::ersetze(QStringLiteral("{CALL}  QSO B4  {MYCALL}"), w);
        QCOMPARE(e.text, QStringLiteral("QSO B4 OE5SOS"));

        // Ein Exchange mit eigener Zone und Nummer.
        w.exchange = QStringLiteral("15 #");
        w.nummer   = 123;
        e = RttyMakros::ersetze(QStringLiteral("{EXCH}"), w);
        QCOMPARE(e.text, QStringLiteral("15 123"));
    }

    void dieVorgabeFolgtN1mm()
    {
        const QVector<RttyMakro> v = RttyMakros::vorgaben();
        QCOMPARE(v.size(), RttyMakros::kAnzahl);
        QCOMPARE(v.at(0).name, QStringLiteral("CQ"));
        QVERIFY(v.at(0).text.contains(QStringLiteral("{MYCALL}")));
        QCOMPARE(v.at(1).name, QStringLiteral("Exch"));
        QVERIFY(v.at(1).text.contains(QStringLiteral("{EXCH}")));
        QCOMPARE(v.at(2).name, QStringLiteral("TU"));
        QVERIFY2(v.at(2).text.contains(QStringLiteral("{LOG}")), "TU loggt nicht");
        QCOMPARE(v.at(7).name, QStringLiteral("AGN"));
        QVERIFY(v.at(10).text.isEmpty());
        QVERIFY(v.at(11).text.isEmpty());
    }

    // ── Zwoelf Tasten im Fenster ────────────────────────────────────
    void zwoelfTastenImFenster()
    {
        RadioModel radio;
        RttyDecoderApplet a(&radio);
        for (int i = 0; i < RttyMakros::kAnzahl; ++i) {
            QVERIFY2(a.makroKnopfForTest(i), qPrintable(QStringLiteral("F%1 fehlt").arg(i + 1)));
        }
        QCOMPARE(a.makroKnopfForTest(0)->text(), QStringLiteral("F1 CQ"));
        QCOMPARE(a.makroKnopfForTest(1)->text(), QStringLiteral("F2 Exch"));
        QCOMPARE(a.makroKnopfForTest(10)->text(), QStringLiteral("F11"));
        QVERIFY2(!a.makroKnopfForTest(10)->isEnabled(), "leere Taste ist bedienbar");
        QVERIFY(a.callFeldForTest());
        QVERIFY(a.exchFeldForTest());
        QVERIFY(a.logKnopfForTest());
    }

    // ── Klick auf ein Rufzeichen im Empfangstext ────────────────────
    void klickAufRufzeichenSetztCall()
    {
        RadioModel radio;
        RttyDecoderApplet a(&radio);
        a.resize(500, 400);
        a.show();
        QVERIFY(QTest::qWaitForWindowExposed(&a));
        a.speiseTextFuerTest(QStringLiteral("CQ TEST DE DL1ABC DL1ABC K\n"));

        QSignalSpy gewaehlt(&a, &RttyDecoderApplet::rufzeichenGewaehlt);
        QVERIFY(klickeWort(a.textAusgabeForTest(), QStringLiteral("DL1ABC")));
        QCOMPARE(a.callFeldForTest()->text(), QStringLiteral("DL1ABC"));
        QCOMPARE(gewaehlt.count(), 1);
        QCOMPARE(gewaehlt.at(0).at(0).toString(), QStringLiteral("DL1ABC"));

        // „TEST" ist kein Rufzeichen: es geht ins Exch-Feld, nicht ins Call.
        a.speiseTextFuerTest(QStringLiteral("OE5SOS DE DL1ABC 599 014 014 K\n"));
        QVERIFY(klickeWort(a.textAusgabeForTest(), QStringLiteral("014")));
        QCOMPARE(a.callFeldForTest()->text(), QStringLiteral("DL1ABC"));
        QCOMPARE(a.exchFeldForTest()->text(), QStringLiteral("014"));
    }

    void wortBeiSchneidetSatzzeichenAb()
    {
        QCOMPARE(RttyDecoderApplet::wortBei(QStringLiteral("DE DL1ABC, K"), 5),
                 QStringLiteral("DL1ABC"));
        QCOMPARE(RttyDecoderApplet::wortBei(QStringLiteral("DE OE5SOS/P K"), 4),
                 QStringLiteral("OE5SOS/P"));
        // Hinter dem letzten Zeichen eines Wortes gilt noch das Wort.
        QCOMPARE(RttyDecoderApplet::wortBei(QStringLiteral("AB CD"), 2), QStringLiteral("AB"));
        QVERIFY(RttyDecoderApplet::wortBei(QStringLiteral("A  B"), 2).isEmpty());
        QVERIFY(RttyDecoderApplet::istRufzeichen(QStringLiteral("OE5SOS/P")));
        QVERIFY(!RttyDecoderApplet::istRufzeichen(QStringLiteral("599")));
        QVERIFY(!RttyDecoderApplet::istRufzeichen(QStringLiteral("5NN")));
        QVERIFY(RttyDecoderApplet::istRufzeichen(QStringLiteral("4X1ABC")));
        QVERIFY(RttyDecoderApplet::istRufzeichen(QStringLiteral("9A1A")));
        QVERIFY(RttyDecoderApplet::istRufzeichen(QStringLiteral("5N7M")));
    }

    // ── F2 sendet den Exchange mit seinem Rufzeichen ────────────────
    void f2SendetDenExchange()
    {
        RadioModel radio;
        radio.installRttyTxForTest();
        SliceModel* s = rttyScheibe(radio);
        QVERIFY(s);
        RttyDecoderApplet a(&radio);
        a.setSlice(s);
        a.callFeldForTest()->setText(QStringLiteral("DL1ABC"));

        a.makroKnopfForTest(1)->click();
        RttyTxSource* q = radio.rttyTxSource();
        QVERIFY(q);
        QVERIFY2(a.sendetGerade(), qPrintable(a.sendeStatusForTest()->text()));
        QCOMPARE(q->text(), QStringLiteral("\r\nDL1ABC 599 001 001 DL1ABC \r\n"));
        a.sendeEndeForTest();
        QVERIFY(!a.sendetGerade());
    }

    // Ohne Call nicht „599 001 001" ins Leere.
    void f2OhneCallSendetNicht()
    {
        RadioModel radio;
        radio.installRttyTxForTest();
        SliceModel* s = rttyScheibe(radio);
        RttyDecoderApplet a(&radio);
        a.setSlice(s);
        a.makroKnopfForTest(1)->click();
        QVERIFY(!a.sendetGerade());
        QCOMPARE(radio.rttyTxSource()->proben(), 0);
        QVERIFY(a.sendeStatusForTest()->text().contains(QStringLiteral("no call")));
    }

    // ── F3 (TU) loggt, zaehlt hoch und leert die Zeile ──────────────
    void tuLoggtUndZaehlt()
    {
        RadioModel radio;
        radio.installRttyTxForTest();
        SliceModel* s = rttyScheibe(radio);
        RttyDecoderApplet a(&radio);
        a.setSlice(s);
        QSignalSpy fertig(&a, &RttyDecoderApplet::qsoFertig);

        QCOMPARE(a.naechsteNummer(), 1);
        a.callFeldForTest()->setText(QStringLiteral("DL1ABC"));
        a.exchFeldForTest()->setText(QStringLiteral("014"));
        a.makroKnopfForTest(2)->click();

        QCOMPARE(fertig.count(), 1);
        const LogEntry e = fertig.at(0).at(0).value<LogEntry>();
        QCOMPARE(e.call, QStringLiteral("DL1ABC"));
        QCOMPARE(e.mode, QStringLiteral("RTTY"));
        QCOMPARE(e.band, QStringLiteral("20m"));
        QCOMPARE(e.rstSent, QStringLiteral("599"));
        QCOMPARE(extra(e, QStringLiteral("STX")), QStringLiteral("1"));
        QCOMPARE(extra(e, QStringLiteral("SRX_STRING")), QStringLiteral("014"));
        QCOMPARE(a.naechsteNummer(), 2);
        QVERIFY(a.callFeldForTest()->text().isEmpty());
        QVERIFY(a.exchFeldForTest()->text().isEmpty());
        // Und TU ging hinaus.
        QCOMPARE(radio.rttyTxSource()->text(), QStringLiteral("\r\nTU OE5SOS TEST \r\n"));
        a.sendeEndeForTest();
    }

    void logOhneCallTutNichts()
    {
        RadioModel radio;
        RttyDecoderApplet a(&radio);
        QSignalSpy fertig(&a, &RttyDecoderApplet::qsoFertig);
        a.logKnopfForTest()->click();
        QCOMPARE(fertig.count(), 0);
    }

    // ── Der Kontakt landet im Logbuch -- derselbe Weg wie FT8 ───────
    void derKontaktGehtInsLogbuch()
    {
        MainWindow mw;
        RttyDecoderApplet* a = mw.rttyAppletForTest();
        QVERIFY(a);
        QSignalSpy fertig(a, &RttyDecoderApplet::qsoFertig);
        a->callFeldForTest()->setText(QStringLiteral("DL1ABC"));
        a->logKnopfForTest()->click();
        QCOMPARE(fertig.count(), 1);
        // MainWindow haengt logExternalQso daran; mehr als „kein Absturz,
        // Verbindung steht" laesst sich ohne Logbuchdatei nicht sagen.
        QVERIFY(QObject::disconnect(a, &RttyDecoderApplet::qsoFertig, nullptr, nullptr));
    }

    // ── F1 in RTTY sendet das RTTY-Makro, NICHT die Sprachansage ────
    //
    // Gegenprobe: ohne die Weiche in MainWindowHotKeyTargets ginge F1
    // an den Sprachspeicher -- in RTTY eine SPRACHansage ueber den Sender.
    void f1InRttyGehtAnsRttyFenster()
    {
        MainWindow mw;
        RadioModel* rm = mw.radioModelForTest();
        QVERIFY(rm);
        rm->installRttyTxForTest();
        auto* conn = new NullVerbindung();
        conn->setState(ConnectionState::Connected);
        rm->injectConnectionForTest(conn);

        SliceModel* s = rm->activeSlice();
        if (!s) { rm->setActiveSlice(rm->addSlice()); s = rm->activeSlice(); }
        QVERIFY(s);
        s->setFrequency(14'085'000.0);
        QPushButton* rtty = knopf(mw, QStringLiteral("RTTY"));
        QVERIFY(rtty);
        rtty->click();
        QCOMPARE(s->dspMode(), DSPMode::DIGL);

        const HotKeySource tastatur{HotKeySourceKind::Keyboard, QString()};
        mw.hotKeyDispatcher()->press(QStringLiteral("voice.msg1"), tastatur);

        RttyDecoderApplet* a = mw.rttyAppletForTest();
        QVERIFY2(rm->rttyTxSource()->text().contains(QStringLiteral("CQ TEST OE5SOS OE5SOS CQ")),
                 qPrintable(QStringLiteral("RTTY-Quelle: »%1«, Status: %2")
                                .arg(rm->rttyTxSource()->text(), a->sendeStatusForTest()->text())));
        QVERIFY2(rm->voiceKeyerPlayer()->state() == VoiceKeyerPlayer::State::Idle,
                 "der Sprachspeicher hat F1 bekommen");

        // Esc stoppt die RTTY-Aussendung.
        QVERIFY(mw.hotKeyDispatcher()->takesKey(QStringLiteral("voice.stop")));
        mw.hotKeyDispatcher()->press(QStringLiteral("voice.stop"), tastatur);
        QVERIFY2(!a->sendetGerade(), "Esc hat die RTTY-Aussendung nicht beendet");

        // F12 ist leer -- es geht nichts hinaus.
        mw.hotKeyDispatcher()->press(QStringLiteral("rtty.msg12"), tastatur);
        QVERIFY(!a->sendetGerade());

        rm->injectConnectionForTest(nullptr);
        delete conn;
    }

    // Ausserhalb von RTTY bleibt F1, was es war.
    void f1InSsbBleibtBeimSprachspeicher()
    {
        MainWindow mw;
        RadioModel* rm = mw.radioModelForTest();
        rm->installRttyTxForTest();
        auto* conn = new NullVerbindung();
        conn->setState(ConnectionState::Connected);
        rm->injectConnectionForTest(conn);
        SliceModel* s = rm->activeSlice();
        if (!s) { rm->setActiveSlice(rm->addSlice()); s = rm->activeSlice(); }
        s->setDspMode(DSPMode::USB);

        const HotKeySource tastatur{HotKeySourceKind::Keyboard, QString()};
        mw.hotKeyDispatcher()->press(QStringLiteral("voice.msg1"), tastatur);
        QCOMPARE(rm->rttyTxSource()->proben(), 0);
        mw.hotKeyDispatcher()->press(QStringLiteral("rtty.msg11"), tastatur);
        QCOMPARE(rm->rttyTxSource()->proben(), 0);

        rm->injectConnectionForTest(nullptr);
        delete conn;
    }
};

QTEST_MAIN(TstRttyContest)
#include "tst_rtty_contest.moc"
