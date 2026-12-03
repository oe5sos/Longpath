// no-port-check: Longpath-eigener Pruefstand.
// =================================================================
// tests/tst_schwebend_keine_briefmarke.cpp  (Longpath)
// =================================================================
//
// Ein schwebendes Fenster geht nicht als Briefmarke auf.
//
// Betreiber am 2026-12-01 an der Flex: nach dem RTTY-Klick oeffnete sich
// das schwebende RTTY-Fenster mit etwa 160x80 -- nur Kopf, Mark/Space und
// dB/LOCK, Text, Bedienung und Senden fehlten. Das Rechteck kam aus dem
// Layoutprofil (zuvor war das Fenster ins schmale Combined-2-Feld
// angedockt) und galt unbesehen.
//
// Gefordert: ein Profilrechteck weit unter dem, was der Inhalt braucht,
// gilt nicht -- das Fenster bekommt seine Startgroesse. Ein vernuenftiges
// Rechteck gilt weiter genau so, wie es gespeichert ist.
//
// =================================================================
// Modification history (Longpath):
//   2026-12-01 — Original fuer Longpath von Martin Fischer (OE5SOS),
//                 KI-gestuetzt ueber Anthropic Claude (Claude Code).
// =================================================================

#include <QtTest/QtTest>

#include <QPushButton>

#include "core/AppSettings.h"
#include "gui/MainWindow.h"
#include "gui/applets/AppletVisibilityController.h"
#include "gui/applets/RttyDecoderApplet.h"
#include "models/RadioModel.h"
#include "models/SliceModel.h"

using namespace Longpath;

namespace {

// Wie am Geraet: eine Scheibe in DIGL, damit das RTTY-Fenster verfuegbar
// und sichtbar ist -- nur dann zeigt das Abloesen es an.
void rttyBereit(MainWindow& mw)
{
    RadioModel* rm = mw.radioModelForTest();
    if (!rm->activeSlice()) { rm->setActiveSlice(rm->addSlice()); }
    rm->activeSlice()->setDspMode(DSPMode::DIGL);
    mw.appletVisibilityForTest()->ensureVisible(QStringLiteral("RttyDecoder"));
}

} // namespace

class TstSchwebendKeineBriefmarke : public QObject
{
    Q_OBJECT

private slots:

    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
    }

    void init()
    {
        // Der Fall mit Martins Profilkopie braucht dessen Stand -- nicht leeren.
        if (qstrcmp(QTest::currentTestFunction(), "mitEchtemProfilstand") == 0) { return; }
        AppSettings::instance().clear();
    }

    // Gegenprobe (alte Fassung): das Fenster steht danach bei 160x80
    // bzw. seiner Untergrenze -- der Inhalt rollt, man sieht nur den Kopf.
    void briefmarkeAusDemProfilGiltNicht()
    {
        MainWindow mw;
        mw.resize(1280, 800);
        mw.show();
        QVERIFY(QTest::qWaitForWindowExposed(&mw));
        rttyBereit(mw);
        RttyDecoderApplet* a = mw.findChild<RttyDecoderApplet*>();
        QVERIFY(a);
        const QSize inhalt = a->minimumSizeHint();

        mw.detachAppletMitRechteckForTest(a, QRect(200, 200, 160, 80));
        QTest::qWait(100);
        QWidget* fenster = a->window();
        QVERIFY2(fenster && fenster != &mw, "nicht abgeloest");
        qInfo().noquote() << "Fenster" << fenster->size() << "Inhalt mindestens" << inhalt;
        QVERIFY2(fenster->height() >= inhalt.height(),
                 qPrintable(QStringLiteral("Briefmarke: %1x%2, der Inhalt braucht %3x%4")
                                .arg(fenster->width()).arg(fenster->height())
                                .arg(inhalt.width()).arg(inhalt.height())));
        QVERIFY(fenster->width() >= inhalt.width());
    }

    // Ein gezogenes, vernuenftiges Rechteck gehoert dem Betreiber.
    void einVernuenftigesRechteckGiltGenau()
    {
        MainWindow mw;
        mw.resize(1280, 800);
        mw.show();
        QVERIFY(QTest::qWaitForWindowExposed(&mw));
        rttyBereit(mw);
        RttyDecoderApplet* a = mw.findChild<RttyDecoderApplet*>();
        QVERIFY(a);
        const QRect gezogen(220, 180, 520, 460);
        mw.detachAppletMitRechteckForTest(a, gezogen);
        QTest::qWait(100);
        QWidget* fenster = a->window();
        QVERIFY(fenster && fenster != &mw);
        QCOMPARE(fenster->size(), gezogen.size());
    }

    // ── Martins Ablauf am 2026-12-01, 12:43 ─────────────────────────
    //
    // Beim Start legt das Profil das RTTY-Fenster mit 525x221 an -- aber
    // verborgen, denn ohne DIGL ist RTTY nicht verfuegbar. Erst der
    // RTTY-Klick zeigt es. Unter Cocoa schrumpft das native Fenster beim
    // ersten show() spontan; hier nachgeahmt mit resize() auf die Groesse,
    // die das Protokoll vom 2026-11-12 nennt. Offscreen tritt das Schrumpfen
    // selbst nie auf.
    //
    // Gegenprobe (alte Fassung): das Fenster bleibt die Briefmarke.
    void verborgenAngelegtDannGezeigtBehaeltDasProfil()
    {
        MainWindow mw;
        mw.resize(1280, 800);
        mw.show();
        QVERIFY(QTest::qWaitForWindowExposed(&mw));
        RadioModel* rm = mw.radioModelForTest();
        if (!rm->activeSlice()) { rm->setActiveSlice(rm->addSlice()); }
        rm->activeSlice()->setDspMode(DSPMode::USB);   // RTTY nicht verfuegbar
        RttyDecoderApplet* a = mw.findChild<RttyDecoderApplet*>();
        QVERIFY(a);

        const QRect ausDemProfil(560, 300, 525, 221);
        mw.detachAppletMitRechteckForTest(a, ausDemProfil);
        QWidget* fenster = a->window();
        QVERIFY2(fenster && fenster != &mw, "nicht abgeloest");
        QVERIFY2(!fenster->isVisible(), "ohne DIGL darf es nicht sichtbar sein");

        // Cocoa: das native Fenster meldet beim ersten show() ~164x30.
        fenster->resize(164, 30);

        // Der RTTY-Klick -- DIGL, Fenster sichtbar und vorne.
        rm->activeSlice()->setDspMode(DSPMode::DIGL);
        mw.appletVisibilityForTest()->ensureVisible(QStringLiteral("RttyDecoder"));
        QTRY_VERIFY_WITH_TIMEOUT(fenster->isVisible(), 2000);
        QTest::qWait(50);
        qInfo().noquote() << "nach dem Zeigen:" << fenster->size();
        QCOMPARE(fenster->size(), ausDemProfil.size());
    }

    // ── Mit Martins echtem Profilstand (nur lokal) ──────────────────
    //
    // LONGPATH_PRUEF_ECHTES_PROFIL=1 und LONGPATH_CONFIG_DIR auf eine KOPIE
    // seiner Einstellungen (Selbstverbindungen darin abgeschaltet). Nie in
    // der CI -- die Datei ist privat und nicht im Baum.
    void mitEchtemProfilstand()
    {
        if (qEnvironmentVariable("LONGPATH_PRUEF_ECHTES_PROFIL") != QStringLiteral("1")) {
            QSKIP("nur lokal mit einer Kopie von Martins Einstellungen");
        }
        // Wie main(): die Einstellungen von der Platte (hier: die Kopie).
        AppSettings::instance().load();
        MainWindow mw;
        mw.resize(1470, 819);
        mw.show();
        QVERIFY(QTest::qWaitForWindowExposed(&mw));
        QTest::qWait(2500);
        RttyDecoderApplet* a = mw.findChild<RttyDecoderApplet*>();
        QVERIFY(a);
        qInfo().noquote() << "nach dem Start: schwebend" << (a->window() != &mw)
                          << "sichtbar" << a->isVisibleTo(&mw);
        // Aus Martins Profil _A_ liegt das RTTY-Fenster jetzt schwebend und
        // verborgen bereit. Cocoa schrumpft es beim ersten show(); offscreen
        // geschieht das nie, also hier nachgeahmt.
        QWidget* vorher = a->window();
        QVERIFY2(vorher != &mw, "Profil _A_ legt das RTTY-Fenster nicht schwebend an");
        const QSize ausDemProfil = vorher->size();
        vorher->resize(164, 30);
        RadioModel* rm = mw.radioModelForTest();
        if (!rm->activeSlice()) { rm->setActiveSlice(rm->addSlice()); }
        rm->activeSlice()->setFrequency(14'087'040.0);
        // Der RTTY-Klick wie live: die Pille der Leiste.
        QPushButton* rtty = nullptr;
        for (QPushButton* b : mw.findChildren<QPushButton*>()) {
            if (b->text() == QStringLiteral("RTTY")) { rtty = b; break; }
        }
        QVERIFY(rtty);
        rtty->click();
        QTest::qWait(300);
        QWidget* fenster = a->window();
        qInfo().noquote() << "nach dem Klick: schwebend" << (fenster != &mw)
                          << "sichtbar" << fenster->isVisible() << fenster->geometry();
        QVERIFY2(fenster != &mw, "das RTTY-Fenster schwebt nach dem Klick nicht");
        QCOMPARE(fenster->size(), ausDemProfil);   // 525x221 aus Martins Profil
    }
};

QTEST_MAIN(TstSchwebendKeineBriefmarke)
#include "tst_schwebend_keine_briefmarke.moc"
