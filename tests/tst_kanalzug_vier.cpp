// no-port-check: Longpath-original test file.
// =================================================================
// tests/tst_kanalzug_vier.cpp  (Longpath)
// =================================================================
// Vier Verbesserungen am Kanalzug vom 2026-12-13: Eingang gehoert zum
// Mikrofon, Pegelzeile immer sichtbar, Monitor hinter ⚙, „Auf Sendung"
// auch an der Flex.
//
// Modification history (Longpath):
//   2026-12-13 — Original fuer Longpath von Martin Fischer,
//                 KI-gestuetzt ueber Anthropic Claude (Claude Code).
// =================================================================

#include <QtTest>
#include <QCheckBox>
#include <QDialog>
#include <QLabel>
#include <QPushButton>
#include <QTabWidget>

#include <cmath>
#include <vector>

#include "core/AppSettings.h"
#include "core/AudioEngine.h"
#include "core/strip/StripChain.h"
#include "core/strip/StripSettings.h"
#include "gui/applets/StripWindow.h"
#include "gui/AuxiliaryWindowLeveler.h"
#include "models/RadioModel.h"

using namespace Longpath;

namespace {
// Toene mit langen Pausen: Scheitelfaktor wie Sprache.
void sprich(StripChain& c, float spitze, double sekunden = 4.5)
{
    std::vector<float> x(480);
    const int bloecke = int(sekunden * 100);
    for (int b = 0; b < bloecke; ++b) {
        for (int i = 0; i < 480; ++i) {
            x[size_t(i)] = (b % 10 == 0)
                ? spitze * float(std::sin(2.0 * M_PI * 700.0 * i / 48000.0))
                : 0.0f;
        }
        c.processMono(x.data(), 480);
    }
}
} // namespace

class TstKanalzugVier : public QObject
{
    Q_OBJECT
private slots:

    void ein_profil_laesst_den_eingang_stehen()
    {
        StripChain c;
        c.prepare(48000.0);
        c.setInputAuto(false);
        c.setInputGainDb(3.0f);
        QVERIFY(StripSettings::saveUserPreset(QStringLiteral("Vier"), c));
        c.setInputAuto(true);
        c.setInputGainDb(18.0f);
        QVERIFY(StripSettings::applyUserPreset(QStringLiteral("Vier"), c));
        QCOMPARE(c.inputAuto(), true);
        QCOMPARE(c.inputGainDb(), 18.0f);
    }

    void jedes_mikrofon_hat_seinen_eingang()
    {
        AppSettings::instance().remove(QStringLiteral("StripInputKnown"));
        RadioModel model;
        StripWindow w(&model);
        StripChain* c = model.stripChain();

        w.wendeEingangAn("mikro-a");
        c->setInputAuto(false);
        c->setInputGainDb(20.0f);
        w.merkeEingang();

        // Ein unbekanntes Mikrofon erbt die +20 dB NICHT.
        w.wendeEingangAn("mikro-b");
        QCOMPARE(c->inputGainDb(), 0.0f);
        c->setInputAuto(true);
        w.merkeEingang();

        w.wendeEingangAn("mikro-a");
        QCOMPARE(c->inputAuto(), false);
        QCOMPARE(c->inputGainDb(), 20.0f);
        w.wendeEingangAn("mikro-b");
        QCOMPARE(c->inputAuto(), true);
    }

    void die_pegelzeile_steht_ueber_allen_reitern()
    {
        RadioModel model;
        StripWindow w(&model);
        w.show();
        StripChain* c = model.stripChain();
        c->prepare(48000.0);
        c->setEnabled(true);
        c->setInputAuto(false);
        c->setInputGainDb(0.0f);
        sprich(*c, 0.02f);                       // -34 dBFS

        auto* tabs = w.findChild<QTabWidget*>();
        auto* note = w.findChild<QLabel*>(QStringLiteral("stripEingangNote"));
        QVERIFY(tabs != nullptr && note != nullptr);
        QVERIFY(!tabs->isAncestorOf(note));
        tabs->setCurrentIndex(tabs->count() - 1);
        QVERIFY(note->isVisible());
        QTRY_VERIFY2(note->text().contains(QStringLiteral("⚠ 22 dB")),
                     qPrintable(note->text()));

        // Der Regler zaehlt mit: +22 dB, und es passt.
        c->setInputGainDb(22.0f);
        QTRY_VERIFY2(!note->text().contains(QStringLiteral("⚠")),
                     qPrintable(note->text()));
    }

    void monitor_und_texte_stehen_hinter_dem_zahnrad()
    {
        RadioModel model;
        StripWindow w(&model);
        w.show();
        auto* opt = w.findChild<QPushButton*>(QStringLiteral("stripOptionen"));
        auto* feld = w.findChild<QWidget*>(QStringLiteral("stripOptionenFeld"));
        auto* lautstaerke = w.findChild<QWidget*>(QStringLiteral("stripLiveVol"));
        auto* hoeren = w.findChild<QCheckBox*>(QStringLiteral("stripLiveBtn"));
        QVERIFY(opt && feld && lautstaerke && hoeren);
        QVERIFY(!lautstaerke->isVisible());
        QVERIFY(hoeren->isVisible());
        opt->click();
        QVERIFY(lautstaerke->isVisible());
    }

    void eine_verlorene_ebene_wird_nachgesetzt()
    {
        QWidget haupt;
        AuxiliaryWindowLeveler wache;
        qApp->installEventFilter(&wache);
        QDialog zug(&haupt);
        int ebene = 3;
        int gehoben = 0;
        wache.setEbenen([&](QWidget*) { return ebene; },
                        [&](QWidget*) { ebene = 3; ++gehoben; });
        zug.show();
        QCOMPARE(wache.pruefeEbenen(true), 0);
        ebene = 0;
        // Nicht die aktive App: dort bleibt er unten.
        QCOMPARE(wache.pruefeEbenen(false), 0);
        QCOMPARE(wache.pruefeEbenen(true), 1);
        QCOMPARE(gehoben, 1);
        // Ein geschlossenes Fenster bleibt liegen.
        ebene = 0;
        zug.hide();
        QCOMPARE(wache.pruefeEbenen(true), 0);
        qApp->removeEventFilter(&wache);
    }

    void der_flex_weg_speist_das_sendebild()
    {
        RadioModel model;
        AudioEngine* ae = model.audioEngine();
        QVERIFY(ae != nullptr);
        std::vector<float> x(4800, 0.25f);
        const auto vorher = ae->txSiphonSpectrum().framesSeen();
        ae->speiseSendeAbgriff(x.data(), int(x.size()));
        QCOMPARE(ae->txSiphonSpectrum().framesSeen() - vorher,
                 4800ULL);

        QFile f(QStringLiteral(LONGPATH_SOURCE_DIR "/src/gui/MainWindow_Flex.cpp"));
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray quelle = f.readAll();
        const int ruf = quelle.indexOf("speiseSendeAbgriff(");
        QVERIFY(ruf > 0);
        QVERIFY(ruf < quelle.indexOf("sendeFlexMikrofonton("));
    }
};

QTEST_MAIN(TstKanalzugVier)
#include "tst_kanalzug_vier.moc"
