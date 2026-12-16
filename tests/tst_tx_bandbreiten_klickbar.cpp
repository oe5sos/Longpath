// no-port-check: Longpath-original test file.
// =================================================================
// tests/tst_tx_bandbreiten_klickbar.cpp  (Longpath)
// =================================================================
// Die Sendebandbreite laesst sich durchklicken.
//
// Betreiber, 2026-10-16: „nur das ich anklicken kann die
// unterschiedlichen bandbreiten durchklicken kann" — und „5k kannst du
// auch bauen".
//
// Bis dahin stand die Bandbreite in der Fussleiste des TX-Fensters nur
// als Zustand; der Kommentar im Aufbau sagte es ausdruecklich
// („Mikrofonquelle und Bandbreite sind ZUSTAND, kein Bedienelement").
//
// Geprueft wird die REGEL (stufeFuer, naechsteStufe) ohne Fenster,
// dazu ein Klick am echten Knopf fuer die Verdrahtung.
//
// Modification history (Longpath):
//   2026-10-16 — Original fuer Longpath von Martin Fischer,
//                 KI-gestuetzt ueber Anthropic Claude (Cowork).
// =================================================================
#include <QtTest>
#include <QPushButton>

#include "core/strip/StripChain.h"
#include "core/strip/StripSettings.h"
#include "core/Sprache.h"
#include "gui/applets/StripWindow.h"
#include "gui/applets/TxApplet.h"
#include <QCheckBox>
#include <QComboBox>
#include "models/RadioModel.h"
#include "models/TransmitModel.h"

using namespace Longpath;

class TstTxBandbreitenKlickbar : public QObject
{
    Q_OBJECT

private slots:
    // Die Knoepfe unter den Schaltern: ein Tipp setzt beide Grenzen und
    // genau dieser Knopf ist gedrueckt.
    void einKnopfJeBreite()
    {
        RadioModel radio;
        TxApplet applet(&radio);
        TransmitModel& tx = radio.transmitModel();
        for (int i = 0; i < TxApplet::kTxStufen; ++i) {
            auto* b = applet.findChild<QPushButton*>(
                QStringLiteral("TxAppletBandwidthBtn%1").arg(i));
            QVERIFY(b);
            b->click();
            QCOMPARE(tx.filterLow(), TxApplet::kTxBandbreiten[i].lowHz);
            QCOMPARE(tx.filterHigh(), TxApplet::kTxBandbreiten[i].highHz);
            for (int k = 0; k < TxApplet::kTxStufen; ++k) {
                QCOMPARE(applet.findChild<QPushButton*>(
                    QStringLiteral("TxAppletBandwidthBtn%1").arg(k))->isChecked(),
                    k == i);
            }
        }
        QVERIFY(applet.findChild<QPushButton*>(
            QStringLiteral("TxAppletStripProfileBtn")));
    }

    // Jedes mitgelieferte Profil laesst sich uebernehmen und laden;
    // fehlende Plugins werden benannt, mit einer Seite zum Laden.
    void mitgelieferteProfileLaden()
    {
        const QStringList namen = StripSettings::shippedProfileNames();
        QCOMPARE(namen.size(), 12);
        for (const QString& n : namen) {
            StripChain kette;
            kette.prepare(48000.0);
            QVERIFY2(StripSettings::installShippedProfile(n), qPrintable(n));
            QVERIFY(StripSettings::userPresetNames().contains(n));
            static_assert(StripChain::kInsertCount == 3);
            QVERIFY2(StripSettings::applyUserPreset(n, kette), qPrintable(n));
            const QStringList fehlen = StripSettings::missingPlugins(n, kette);
            if (fehlen.isEmpty()) { continue; }
            const QString text = TxApplet::pluginHinweis(fehlen);
            QVERIFY2(!text.contains(QStringLiteral("au:")), qPrintable(text));
            QVERIFY2(!TxApplet::pluginSeiten(fehlen).isEmpty(), qPrintable(n));
#ifdef Q_OS_MACOS
            QVERIFY2(text.contains(QStringLiteral("Download")), qPrintable(text));
#else
            // Auf Windows und Linux: kein "nicht installiert", kein Download.
            QVERIFY2(!text.contains(QStringLiteral("not installed")), qPrintable(text));
            QVERIFY2(!text.contains(QStringLiteral("Download")), qPrintable(text));
#endif
        }
        QVERIFY(!StripSettings::installShippedProfile(QStringLiteral("gibtsnicht")));
    }

    // Ein Profil bringt seine Bandbreite mit; Speichern loescht eine alte.
    void profilMerktDieBandbreite()
    {
        int low = 0;
        int high = 0;
        QVERIFY(StripSettings::presetBandwidth(
            QStringLiteral("K1GMM_ATM25"), low, high));
        QCOMPARE(low, 40);
        QCOMPARE(high, 4000);

        StripChain kette;
        kette.prepare(48000.0);
        const QString n = QStringLiteral("Pruefprofil");
        QVERIFY(StripSettings::saveUserPreset(n, kette));
        QVERIFY(!StripSettings::presetBandwidth(n, low, high));
        StripSettings::setPresetBandwidth(n, 100, 3100);
        QVERIFY(StripSettings::presetBandwidth(n, low, high));
        QCOMPARE(low, 100);
        QCOMPARE(high, 3100);
        QVERIFY(StripSettings::saveUserPreset(n, kette));
        QVERIFY(!StripSettings::presetBandwidth(n, low, high));
    }

    // „Strip" im TX-Feld schaltet die Kette und zeigt ihren Stand.
    void stripSchalterSchaltetDieKette()
    {
        RadioModel model;
        TxApplet applet(&model);
        auto* b = applet.findChild<QPushButton*>(
            QStringLiteral("TxAppletStripSwitchBtn"));
        QVERIFY(b);
        StripChain* c = model.stripChain();
        QVERIFY(c);
        QVERIFY(!b->isChecked());
        b->click();
        QVERIFY(c->isEnabled());
        QVERIFY(b->isChecked());
        b->click();
        QVERIFY(!c->isEnabled());
        c->setEnabled(true);
        applet.zeigeKanalzug();
        QVERIFY(b->isChecked());
    }

    // Auch das Kanalzug-Fenster bietet die mitgelieferten an.
    void kanalzugFensterZeigtDieMitgelieferten()
    {
        const QString n = QStringLiteral("K1GMM_KB2UKA");
        StripSettings::removeUserPreset(n);
        RadioModel model;
        StripWindow fenster(&model);
        auto* box = fenster.findChild<QComboBox*>(
            QStringLiteral("stripPresetBox"));
        QVERIFY(box);
        const int i = box->findData(n);
        QVERIFY(i >= 0);
        box->setCurrentIndex(i);
        QVERIFY(StripSettings::userPresetNames().contains(n));
        QCOMPARE(box->currentData().toString(), n);
    }

    // Die Stellen fuer Plugins heissen nach der Reihenfolge der Kette, wie
    // sie steht -- nicht nach der Stufennummer ("vor Tube" an Stelle 1,
    // obwohl das Profil dort das Gate hat).
    void stellenHeissenNachDerReihenfolge()
    {
        RadioModel model;
        StripChain* c = model.stripChain();
        QVERIFY(c);
        StripChain::Order folge = StripChain::defaultOrder();
        std::rotate(folge.begin(), folge.begin() + 3, folge.end());
        c->setStageOrder(folge);
        QCOMPARE(c->stageOrder(), folge);
        // Das Fenster liest beim Bau den gespeicherten Stand.
        StripSettings::save(*c);
        StripWindow fenster(&model);
        bool gefunden = false;
        for (QComboBox* box : fenster.findChildren<QComboBox*>()) {
            // Die Stellenfelder: eine Stelle je Stufe und eine hinter dem
            // Begrenzer, ohne leeren Platz am Anfang.
            if (box->count() != StripChain::kStageCount + 1
                || (box->itemData(0).toString().isEmpty()
                    && box->itemText(0).contains(QStringLiteral("empty")))) {
                continue;
            }
            gefunden = true;
            for (int i = 0; i < StripChain::kStageCount; ++i) {
                const QString soll = Sprache::T(QStringLiteral("before %1")).arg(
                    QString::fromLatin1(StripChain::stageName(folge[size_t(i)])));
                QCOMPARE(box->itemText(i), soll);
            }
        }
        QVERIFY(gefunden);
        // Nichts Gedrehtes im gemeinsamen Speicher der Pruefungen lassen.
        c->setStageOrder(StripChain::defaultOrder());
        StripSettings::save(*c);
    }

    // Haken im Fenster und Stand der Kette duerfen nicht auseinanderlaufen:
    // steht der Haken schon auf "ein" und die Kette ist aus, muss
    // setStripOn(true) die Kette einschalten (setChecked allein tut das
    // nicht, es loest kein toggled() aus). Gemeldet von der App-Sitzung
    // am 15.12.: Fenster "ein", TCI meldete strip_profil_ist "aus".
    void haekchenUndKetteBleibenGleich()
    {
        RadioModel model;
        StripWindow fenster(&model);
        StripChain* c = model.stripChain();
        QVERIFY(c);
        auto* haken = fenster.findChild<QCheckBox*>(QStringLiteral("stripMaster"));
        QVERIFY(haken);
        fenster.setStripOn(true);
        QVERIFY(c->isEnabled());
        QVERIFY(haken->isChecked());
        // Die Kette wird an der Seite ausgeschaltet; der Haken weiss es nicht.
        c->setEnabled(false);
        QVERIFY(haken->isChecked());
        fenster.setStripOn(true);
        QVERIFY(c->isEnabled());
        fenster.setStripOn(false);
        QVERIFY(!c->isEnabled());
        QVERIFY(!haken->isChecked());
    }

    // Bild des TX-Feldes, schmal und breit, wenn LONGPATH_BILD gesetzt ist.
    void bild()
    {
        const QString ziel = qEnvironmentVariable("LONGPATH_BILD");
        if (ziel.isEmpty()) { QSKIP("kein Bild verlangt"); }
        RadioModel radio;
        TxApplet applet(&radio);
        radio.transmitModel().setFilterLow(40);
        radio.transmitModel().setFilterHigh(4000);
        for (int w : {269, 420}) {
            applet.resize(w, applet.sizeHint().height());
            QVERIFY(applet.grab().save(QStringLiteral("%1-%2.png").arg(ziel).arg(w)));
        }
    }

    // Jede Stufe wird erkannt, wenn sie genau eingestellt ist.
    void jedeStufeWirdErkannt()
    {
        QCOMPARE(TxApplet::stufeFuer(100, 2900), 0);
        QCOMPARE(TxApplet::stufeFuer(100, 3100), 1);
        QCOMPARE(TxApplet::stufeFuer(100, 3400), 2);
        QCOMPARE(TxApplet::stufeFuer( 50, 3650), 3);   // Martins ESSB
        QCOMPARE(TxApplet::stufeFuer( 40, 4000), 4);
        QCOMPARE(TxApplet::stufeFuer( 40, 5000), 5);   // wie Zeus
        QCOMPARE(TxApplet::stufeFuer( 40, 8000), 6);
    }

    // Durchklicken erreicht alle sieben und laeuft dann um — sonst
    // bliebe eine Stufe unerreichbar.
    void durchklickenErreichtAlleUndLaeuftUm()
    {
        int low = 100, high = 2900;      // Stufe 0
        QVector<int> gesehen;
        for (int i = 0; i < TxApplet::kTxStufen; ++i) {
            const int n = TxApplet::naechsteStufe(low, high);
            gesehen.append(n);
            // Die naechste Stufe als neuen Stand annehmen.
            switch (n) {
                case 0: low = 100; high = 2900; break;
                case 1: low = 100; high = 3100; break;
                case 2: low = 100; high = 3400; break;
                case 3: low =  50; high = 3650; break;
                case 4: low =  40; high = 4000; break;
                case 5: low =  40; high = 5000; break;
                case 6: low =  40; high = 8000; break;
                default: QFAIL("Stufe ausserhalb");
            }
        }
        QCOMPARE(gesehen, QVector<int>({1, 2, 3, 4, 5, 6, 0}));
    }

    // Eine Breite, die auf keiner Stufe liegt (im Feinblatt von Hand
    // gesetzt oder aus einem fremden Profil), geht auf die naechst
    // GROESSERE — nicht zurueck auf die schmalste, was mitten im
    // Betrieb die Bandbreite zusammenziehen wuerde.
    void eineFremdeBreiteGehtAufDieNaechstgroessere()
    {
        // 2950 Hz breit: zwischen 2.8k (2800) und 3.0k (3000).
        QCOMPARE(TxApplet::stufeFuer(100, 3050), -1);
        QCOMPARE(TxApplet::naechsteStufe(100, 3050), 1);   // 3.0k

        // 4000 Hz breit: zwischen 4.0k (3960) und 5.0k (4960).
        QCOMPARE(TxApplet::naechsteStufe(100, 4100), 5);   // 5.0k

        // Gleich BREIT, aber andere Grenzen (150-3150 ist wie 3.0k
        // genau 3000 Hz): es geht auf die naechste ECHT groessere.
        // Sonst aendert ein Klick die Breite nicht, und es sieht aus,
        // als haette er nicht gewirkt.
        QCOMPARE(TxApplet::naechsteStufe(150, 3150), 2);   // 3.3k
    }

    // Breiter als alle Stufen: wieder von vorn, statt steckenzubleiben.
    void breiterAlsAlleFaengtVonVornAn()
    {
        QCOMPARE(TxApplet::naechsteStufe(20, 9500), 0);
    }

    // Die Reihe ist aufsteigend — darauf beruht „die naechstgroessere".
    void dieStufenSindAufsteigend()
    {
        int vorher = 0;
        for (int i = 0; i < TxApplet::kTxStufen; ++i) {
            const int breite = TxApplet::kTxBandbreiten[i].highHz
                               - TxApplet::kTxBandbreiten[i].lowHz;
            QVERIFY2(breite > vorher,
                     qPrintable(QStringLiteral("Stufe %1 (%2) ist nicht "
                                               "breiter als die davor")
                                    .arg(i)
                                    .arg(QLatin1String(
                                        TxApplet::kTxBandbreiten[i].name))));
            vorher = breite;
        }
    }

    // Und am echten Knopf: ein Klick setzt BEIDE Grenzen. Nur die
    // obere zu aendern liesse den Hochpass der vorigen Stufe stehen.
    void einKlickSetztBeideGrenzen()
    {
        RadioModel radio;
        TxApplet applet(&radio);

        TransmitModel& tx = radio.transmitModel();
        tx.setFilterLow(100);
        tx.setFilterHigh(2900);

        QPushButton* knopf = applet.txFilterButtonForTest();
        QVERIFY2(knopf, "die Bandbreite muss ein Knopf sein, kein Label");
        QVERIFY2(!knopf->text().isEmpty(), "der Knopf muss die Breite zeigen");

        knopf->click();
        QCOMPARE(tx.filterLow(), 100);
        QCOMPARE(tx.filterHigh(), 3100);

        // Weiter bis zu der Stufe, an der sich AUCH die untere Grenze
        // aendert — genau dort faellt auf, wenn nur eine gesetzt wird.
        knopf->click();                       // 3.3k
        knopf->click();                       // 3.6k: low 50
        QCOMPARE(tx.filterLow(), 50);
        QCOMPARE(tx.filterHigh(), 3650);

        knopf->click();                       // 4.0k: low 40
        QCOMPARE(tx.filterLow(), 40);
        QCOMPARE(tx.filterHigh(), 4000);

        knopf->click();                       // 5.0k
        QCOMPARE(tx.filterLow(), 40);
        QCOMPARE(tx.filterHigh(), 5000);

        knopf->click();                       // 8.0k
        QCOMPARE(tx.filterHigh(), 8000);

        knopf->click();                       // wieder 2.8k
        QCOMPARE(tx.filterLow(), 100);
        QCOMPARE(tx.filterHigh(), 2900);
    }
};

QTEST_MAIN(TstTxBandbreitenKlickbar)
#include "tst_tx_bandbreiten_klickbar.moc"
