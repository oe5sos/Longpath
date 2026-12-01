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

    void init() { AppSettings::instance().clear(); }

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
};

QTEST_MAIN(TstSchwebendKeineBriefmarke)
#include "tst_schwebend_keine_briefmarke.moc"
