// =================================================================
// tests/tst_msk144_applet_bild.cpp  (Longpath)
// =================================================================
//
// Das ECHTE Applet als Bild — nicht der Entwurf.
//
// `design-entwuerfe-als-einzelblaetter`: „Nach der Wahl mit dem
// ECHTEN Widget nachrendern — freihand nachgemalte Entwürfe sehen
// im eingebauten Zustand anders aus."
//
// Entwurf C (Liste + Burst-Streifen) ist gewählt. Dieser Lauf baut
// das gebaute Applet, füttert es mit drei Betriebsfällen und legt
// je ein PNG ab.
//
// =================================================================
// Modification history (Longpath):
//   2026-11-05 — Original for Longpath by Martin Fischer (OE5SOS),
//                 AI-assisted via Anthropic Claude (Claude Code).
// =================================================================

#include <QtTest>

#include <QDir>
#include <QPixmap>
#include <QStandardPaths>
#include <QTableWidget>

#include "gui/MainWindow.h"
#include "gui/applets/Msk144Applet.h"

using namespace Longpath;

namespace {

void melde(Msk144Applet* a, const QDateTime& p, const QString& text,
           double t, int snr, double hz, double dauerMs,
           const QString& rapport)
{
    Msk144Decode d;
    d.text = text;
    d.tSekunden = t;
    d.snrDb = snr;
    d.freqHz = hz;
    d.dauerMs = dauerMs;
    d.msRapport = rapport;
    d.kennung = QStringLiteral("*");
    QMetaObject::invokeMethod(a, "onZeile", Qt::DirectConnection,
                              Q_ARG(Longpath::Msk144Decode, d),
                              Q_ARG(QDateTime, p));
}

} // namespace

class TstMsk144AppletBild : public QObject
{
    Q_OBJECT

private slots:

    void initTestCase() { QStandardPaths::setTestModeEnabled(true); }

    void dreiBetriebsfaelleAlsBild()
    {
        const QString ziel = QDir::homePath()
            + QStringLiteral("/Longpath/werkzeug/msk144-entwuerfe-2026-11-05");
        QDir().mkpath(ziel);

        const QDateTime p =
            QDateTime::fromString(QStringLiteral("2026-11-05T20:14:00Z"),
                                  Qt::ISODate);

        struct Fall { const char* name; int stufe; };
        const Fall faelle[3] = {
            {"gebaut-1-leer", 0},
            {"gebaut-2-ein-burst", 1},
            {"gebaut-3-voll", 2}};

        for (const Fall& f : faelle) {
            MainWindow mw;
            Msk144Applet* a = mw.msk144AppletForTest();
            QVERIFY2(a != nullptr, "kein Applet");

            a->resize(340, 186);
            a->show();

            if (f.stufe >= 1) {
                // Erst ohne Dauer (der Burst läuft), dann mit — so
                // meldet es der Dekoder wirklich.
                melde(a, p, QStringLiteral("CQ OE5SOS JN78"), 3.4, -14, 1498,
                      0.0, QString());
                melde(a, p, QStringLiteral("CQ OE5SOS JN78"), 3.4, -14, 1498,
                      600.0, QStringLiteral("36"));
            }
            if (f.stufe >= 2) {
                melde(a, p, QStringLiteral("CQ DL7ABC JO41"), 4.1, -19, 1502,
                      140.0, QStringLiteral("26"));
                melde(a, p, QStringLiteral("OE5SOS DL7ABC +01"), 8.8, -11,
                      1497, 1100.0, QStringLiteral("47"));
                melde(a, p, QStringLiteral("OE5SOS DL7ABC R+03"), 12.6, -16,
                      1499, 320.0, QStringLiteral("27"));
            }

            QCoreApplication::processEvents();
            const QPixmap bild = a->grab();
            const QString datei = ziel + QStringLiteral("/msk144-applet-")
                                + QString::fromLatin1(f.name)
                                + QStringLiteral(".png");
            QVERIFY2(bild.save(datei), qPrintable(datei));
            qInfo("  %s", qPrintable(datei));
        }
    }

    /// Nebenbei belegt: die zweite Meldung desselben Bursts ergänzt
    /// die Zeile, sie legt keine neue an.
    void diezweiteMeldungErgaenztStattAnzulegen()
    {
        MainWindow mw;
        Msk144Applet* a = mw.msk144AppletForTest();
        QVERIFY(a != nullptr);
        const QDateTime p = QDateTime::currentDateTimeUtc();

        melde(a, p, QStringLiteral("CQ OE5SOS JN78"), 3.4, -14, 1498, 0.0,
              QString());
        QCOMPARE(a->zeilenImFenster(), 1);

        melde(a, p, QStringLiteral("CQ OE5SOS JN78"), 3.4, -14, 1498, 600.0,
              QStringLiteral("36"));
        QVERIFY2(a->zeilenImFenster() == 1,
                 qPrintable(QStringLiteral("%1 Zeilen -- dann steht jeder "
                                           "Burst doppelt im Fenster")
                                .arg(a->zeilenImFenster())));

        // Und die Dauer ist jetzt da.
        QTableWidget* t = a->tableForTest();
        QVERIFY(t != nullptr);
        QVERIFY(t->item(0, 3) != nullptr);
        QCOMPARE(t->item(0, 3)->text(), QStringLiteral("600"));
    }
};

QTEST_MAIN(TstMsk144AppletBild)
#include "tst_msk144_applet_bild.moc"
