// =================================================================
// tests/tst_kombi_ausrichtung_rx_phone.cpp  (Longpath)
// =================================================================
//
// Der RX- und der Phone/CW-Reiter im Combined-Feld sitzen oben, wie der
// TX-Reiter -- kein Leerraum zwischen den Zeilen, kein gestreckter
// Anzeigekasten. Martins Befund (2026-11-24): „rx schlecht, phone auch
// schlecht". Gemessen an der Geometrie, nicht am Bild.
//
// Modification history (Longpath):
//   2026-11-24 — Martin Fischer (OE5SOS), AI-assisted via Anthropic
//                 Claude.
// =================================================================

#include <QtTest>

#include <QAbstractButton>
#include <QAbstractSlider>
#include <QComboBox>
#include <QLabel>

#include "gui/applets/KombiApplet.h"
#include "gui/applets/PhoneCwApplet.h"
#include "gui/applets/RxApplet.h"
#include "gui/widgets/BandwidthFilterPane.h"
#include "models/RadioModel.h"
#include "models/SliceModel.h"

using namespace Longpath;

class TestKombiAusrichtungRxPhone : public QObject
{
    Q_OBJECT

private slots:
    // Der Anzeigekasten „-50 dB" (DEXP) wird nicht auf die Hoehe der
    // Schieberspalte gestreckt: feste 20 px, mittig in der Zeile.
    void dexpAnzeigeIstNichtGestreckt()
    {
        // Feld zuerst: es wird zuletzt zerstoert, die Panels gehoeren ihm.
        KombiApplet feld(nullptr);
        RadioModel radio;
        PhoneCwApplet phone(&radio, nullptr);
        feld.resize(445, 885);
        feld.nimmAuf(&phone);
        feld.show();
        QTest::qWaitForWindowExposed(&feld);

        QLabel* dexp = phone.findChild<QLabel*>(QStringLiteral("PhoneCwDexpValue"));
        QVERIFY2(dexp, "DEXP-Anzeige nicht gefunden");
        QCOMPARE(dexp->height(), 20);
    }

    // Die Durchlassflaeche im RX-Reiter steht oben links unter dem
    // Schritt, nicht unten im Feld.
    void rxDurchlassSitztOben()
    {
        KombiApplet feld(nullptr);
        RadioModel radio;
        int id = radio.sliceById(0) ? 0 : radio.addSlice();
        SliceModel* slice = radio.sliceById(id);
        QVERIFY(slice);

        RxApplet rx(slice, &radio, nullptr);
        feld.resize(445, 885);
        feld.nimmAuf(&rx);
        feld.show();
        QTest::qWaitForWindowExposed(&feld);

        auto* pane = rx.findChild<BandwidthFilterPane*>();
        QVERIFY2(pane, "Durchlassflaeche nicht gefunden");
        const QPoint oben = pane->mapTo(&feld, QPoint(0, 0));
        QVERIFY2(oben.y() < feld.height() / 2,
                 qPrintable(QStringLiteral("Durchlassflaeche bei y=%1, Feldhoehe %2")
                                .arg(oben.y()).arg(feld.height())));
    }

    // 2026-11-30: „das Combined-Fenster hatten wir im Bereich RX bereits
    // anders gebaut". Seit dem 26.11. verteilten sich die Regler ueber die
    // ganze Hoehe. Sie stehen kompakt direkt unter der Betriebsart, breit
    // wie schmal; der freie Platz bleibt unten.
    void rxReglerStehenKompaktUnterDerBetriebsart_data()
    {
        QTest::addColumn<int>("breite");
        QTest::newRow("nebeneinander") << 445;
        QTest::newRow("untereinander") << 290;
    }

    void rxReglerStehenKompaktUnterDerBetriebsart()
    {
        QFETCH(int, breite);
        KombiApplet feld(nullptr);
        RadioModel radio;
        int id = radio.sliceById(0) ? 0 : radio.addSlice();
        SliceModel* slice = radio.sliceById(id);
        QVERIFY(slice);

        RxApplet rx(slice, &radio, nullptr);
        feld.resize(breite, 885);
        feld.nimmAuf(&rx);
        feld.show();
        QTest::qWaitForWindowExposed(&feld);
        QTest::qWait(100);

        auto lage = [&](const QWidget* w) {
            return QRect(w->mapTo(&feld, QPoint(0, 0)), w->size());
        };
        QComboBox* art = nullptr;
        for (QComboBox* c : rx.findChildren<QComboBox*>()) {
            if (c->findText(QStringLiteral("LSB")) >= 0) { art = c; break; }
        }
        QVERIFY2(art, "Betriebsartwahl nicht gefunden");
        const int unterArt = lage(art).bottom();

        int erste = feld.height();
        int letzte = 0;
        for (QWidget* w : rx.findChildren<QWidget*>()) {
            const bool regler = qobject_cast<QAbstractSlider*>(w)
                || qobject_cast<QAbstractButton*>(w);
            if (!regler || !w->isVisibleTo(&feld)) { continue; }
            const QRect r = lage(w);
            if (r.top() <= unterArt) { continue; }
            erste = qMin(erste, r.top());
            letzte = qMax(letzte, r.bottom());
        }
        const QString mass = QStringLiteral(
            "Betriebsart endet %1, erster Regler %2, letzter %3")
            .arg(unterArt).arg(erste).arg(letzte);
        QVERIFY2(erste - unterArt < 70, qPrintable(mass));
        QVERIFY2(letzte - unterArt < 480, qPrintable(mass));
    }
};

QTEST_MAIN(TestKombiAusrichtungRxPhone)
#include "tst_kombi_ausrichtung_rx_phone.moc"
