// SPDX-License-Identifier: GPL-3.0-or-later
// =================================================================
// tests/tst_kombi_stapel_bleibt.cpp  (Longpath)
// =================================================================
// no-port-check: Longpath-original.
//
// Betreiber, 2026-12-11: „kann man im combined fenster ein RX/TX Fenster
// gemeinsam machen, sprich eines oben, das andere darunter, um platz zu
// sparen." Aufgeklappt stehen RX und TX uebereinander.
// =================================================================

#include <QtTest/QtTest>
#include <QDir>
#include <QPushButton>

#include "core/AppSettings.h"
#include "gui/applets/KombiApplet.h"
#include "gui/applets/RxApplet.h"
#include "gui/applets/TxApplet.h"
#include "models/RadioModel.h"
#include "models/SliceModel.h"

using namespace Longpath;

class TstKombiStapelBleibt : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        AppSettings::instance().setValue(QStringLiteral("Kombi/RxTxGemeinsam"),
                                         QStringLiteral("False"));
    }

    // Mit den echten Panels in der Fenstergroesse des Betreibers:
    // TX oben in seiner eigenen Hoehe, RX schliesst direkt an, alles drin.
    void uebereinanderOhneLuecke()
    {
        KombiApplet feld(nullptr);
        RadioModel radio;
        const int id = radio.sliceById(0) ? 0 : radio.addSlice();
        RxApplet rx(radio.sliceById(id), &radio, nullptr);
        TxApplet tx(&radio, nullptr);
        QWidget rotor;
        rotor.setObjectName(QStringLiteral("RotorLog"));
        rotor.setWindowTitle(QStringLiteral("Rotor / Log"));
        feld.resize(317, 645);
        feld.nimmAuf(&tx);
        feld.nimmAuf(&rotor);
        feld.nimmAuf(&rx);
        feld.show();
        feld.setRxTxGemeinsam(true);
        QTest::qWait(60);

        QVERIFY(feld.aufgeklappt());
        QVERIFY(tx.isVisible() && rx.isVisible() && !rotor.isVisible());
        QCOMPARE(tx.height(), tx.sizeHint().height());
        const int luecke = rx.y() - (tx.y() + tx.height());
        QVERIFY2(luecke >= 0 && luecke <= 12, qPrintable(QString::number(luecke)));
        QVERIFY(rx.height() >= rx.minimumSizeHint().height());
        QVERIFY(feld.minimumSizeHint().height() <= 645);

        const QString ziel = qEnvironmentVariable("LONGPATH_GRAB_DIR");
        if (!ziel.isEmpty()) {
            QDir().mkpath(ziel);
            QVERIFY(feld.grab().save(ziel + QStringLiteral("/rx-tx-uebereinander.png")));
        }

        // Rotor/Log ist weiter eine eigene Seite; zurueck auf RX stehen
        // wieder beide da, ohne neuen Doppelklick.
        feld.zeigeSeite(1);
        QVERIFY(!feld.aufgeklappt());
        QCOMPARE(feld.aktuelleSeiteForTest(), &rotor);
        feld.zeigeSeite(2);
        QVERIFY(feld.aufgeklappt());
        QCOMPARE(feld.seite(), 2);

        feld.setRxTxGemeinsam(false);
        QVERIFY(!feld.aufgeklappt());
        QCOMPARE(feld.aktuelleSeiteForTest(), static_cast<QWidget*>(&rx));

        feld.gibFrei(&tx);
        feld.gibFrei(&rotor);
        feld.gibFrei(&rx);
    }

    // Neustart: ein neues Feld mit denselben Panels beginnt uebereinander.
    void bleibtNachNeustart()
    {
        RadioModel radio;
        const int id = radio.sliceById(0) ? 0 : radio.addSlice();
        RxApplet rx(radio.sliceById(id), &radio, nullptr);
        TxApplet tx(&radio, nullptr);
        {
            KombiApplet vorher(nullptr);
            vorher.nimmAuf(&tx);
            vorher.nimmAuf(&rx);
            vorher.setRxTxGemeinsam(true);
            vorher.gibFrei(&tx);
            vorher.gibFrei(&rx);
        }
        KombiApplet nachher(nullptr);
        nachher.nimmAuf(&tx);
        nachher.nimmAuf(&rx);
        nachher.zeigeSendeseite();   // so beginnt jeder Start
        QVERIFY(nachher.aufgeklappt());
        nachher.gibFrei(&tx);
        QVERIFY(!nachher.aufgeklappt());
        nachher.gibFrei(&rx);
    }

    // Der echte Doppelklick auf den Reiter: an, und beim zweiten Mal aus.
    void doppelklickSchaltet()
    {
        KombiApplet feld(nullptr);
        RadioModel radio;
        const int id = radio.sliceById(0) ? 0 : radio.addSlice();
        RxApplet rx(radio.sliceById(id), &radio, nullptr);
        TxApplet tx(&radio, nullptr);
        feld.resize(317, 645);
        feld.nimmAuf(&tx);
        feld.nimmAuf(&rx);
        feld.show();
        QVERIFY(QTest::qWaitForWindowExposed(&feld));

        const auto reiter = [&feld](int i) -> QPushButton* {
            for (QPushButton* b : feld.findChildren<QPushButton*>()) {
                if (b->property("kombiSeite").isValid() && b->isVisible()
                    && b->property("kombiSeite").toInt() == i) {
                    return b;
                }
            }
            return nullptr;
        };
        const auto doppelt = [&reiter](int i) {
            QPushButton* b = reiter(i);
            QVERIFY(b);
            const QPoint p = b->rect().center();
            QTest::mouseClick(b, Qt::LeftButton, {}, p);
            QTest::mouseDClick(reiter(i), Qt::LeftButton, {}, p);
            QTest::mouseRelease(reiter(i), Qt::LeftButton, {}, p);
            QCoreApplication::processEvents();
        };

        doppelt(1);
        QVERIFY(feld.rxTxGemeinsam());
        QVERIFY(feld.aufgeklappt());
        QVERIFY(reiter(0)->isChecked() && reiter(1)->isChecked());

        doppelt(0);
        QVERIFY(!feld.rxTxGemeinsam());
        QVERIFY(!feld.aufgeklappt());
        QVERIFY(reiter(0)->isChecked() && !reiter(1)->isChecked());

        feld.gibFrei(&tx);
        feld.gibFrei(&rx);
    }
};

QTEST_MAIN(TstKombiStapelBleibt)
#include "tst_kombi_stapel_bleibt.moc"
