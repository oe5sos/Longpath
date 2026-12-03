// no-port-check: Longpath-eigener Pruefstand.
// =================================================================
// tests/tst_rtty_schmal.cpp  (Longpath)
// =================================================================
//
// Das RTTY-Fenster im schmalen Feld: umbrechen, nicht abschneiden.
//
// Betreiber am 2026-12-01: auf das schmale Combined-2-Feld gezogen war
// das RTTY-Fenster abgeschnitten („Send/Empf. halb weg"). Seine Regel
// vom selben Tag: alles passt sich der Breite an -- nichts abschneiden,
// nichts hinausragen.
//
// Nachgestellt wie im Combined-Feld: ein Rollbereich, der waagerecht
// rollen darf, mit einem schmalen Sichtfenster. Gefordert: das Fenster
// passt hinein (kein waagerechtes Rollen noetig), und kein Bedienelement
// ist unter seine Mindestgroesse gequetscht oder ragt hinaus.
//
// =================================================================
// Modification history (Longpath):
//   2026-12-01 — Original fuer Longpath von Martin Fischer (OE5SOS),
//                 KI-gestuetzt ueber Anthropic Claude (Claude Code).
// =================================================================

#include <QtTest/QtTest>

#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSlider>

#include "core/AppSettings.h"
#include "gui/applets/RttyDecoderApplet.h"
#include "models/RadioModel.h"

using namespace Longpath;

class TstRttySchmal : public QObject
{
    Q_OBJECT

private slots:

    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
    }

    void init() { AppSettings::instance().clear(); }

    void schmalesFeldBrichtUm_data()
    {
        QTest::addColumn<int>("breite");
        QTest::newRow("Combined 2 schmal") << 200;
        QTest::newRow("Spalte") << 280;
        QTest::newRow("breit") << 600;
    }

    void schmalesFeldBrichtUm()
    {
        QFETCH(int, breite);
        RadioModel radio;
        QScrollArea feld;
        feld.setWidgetResizable(true);
        feld.setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        feld.setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        auto* a = new RttyDecoderApplet(&radio);
        feld.setWidget(a);
        feld.resize(breite, 900);
        feld.show();
        QVERIFY(QTest::qWaitForWindowExposed(&feld));
        QTest::qWait(50);

        // Fuer das Auge: mit LONGPATH_BILDER_DIR liegt das Feld als PNG dort.
        if (const QByteArray dir = qgetenv("LONGPATH_BILDER_DIR"); !dir.isEmpty()) {
            feld.grab().save(QString::fromLocal8Bit(dir)
                             + QStringLiteral("/rtty-%1.png").arg(breite));
        }
        // Wer treibt die Mindestbreite? Steht bei einem Fehlschlag im Protokoll.
        if (a->width() > feld.viewport()->width()) {
            for (QWidget* w : a->findChildren<QWidget*>()) {
                if (w->isVisibleTo(a) && w->minimumSizeHint().width() > breite / 2) {
                    qInfo().noquote() << "breit:" << w->metaObject()->className()
                                      << w->minimumSizeHint().width()
                                      << (qobject_cast<QLabel*>(w)
                                              ? qobject_cast<QLabel*>(w)->text() : QString());
                }
            }
        }
        // Kein waagerechtes Rollen: das Fenster passt in die Breite.
        QVERIFY2(a->width() <= feld.viewport()->width(),
                 qPrintable(QStringLiteral("Fenster %1 px breit, Feld %2 px")
                                .arg(a->width()).arg(feld.viewport()->width())));

        // Und kein Bedienelement gequetscht oder hinausragend.
        QList<QWidget*> elemente;
        for (QWidget* w : a->findChildren<QPushButton*>()) { elemente << w; }
        for (QWidget* w : a->findChildren<QSlider*>()) { elemente << w; }
        for (QWidget* w : a->findChildren<QLineEdit*>()) { elemente << w; }
        for (QWidget* w : a->findChildren<QComboBox*>()) { elemente << w; }
        QVERIFY(!elemente.isEmpty());
        for (QWidget* w : elemente) {
            if (!w->isVisibleTo(a)) { continue; }
            const QRect r(w->mapTo(a, QPoint(0, 0)), w->size());
            const QString wer = w->objectName().isEmpty()
                                    ? QString::fromLatin1(w->metaObject()->className())
                                          + QLatin1Char(' ')
                                          + (qobject_cast<QPushButton*>(w)
                                                 ? qobject_cast<QPushButton*>(w)->text()
                                                 : QString())
                                    : w->objectName();
            QVERIFY2(r.right() < a->width(),
                     qPrintable(QStringLiteral("%1 ragt hinaus: rechts %2, Fenster %3")
                                    .arg(wer).arg(r.right()).arg(a->width())));
            QVERIFY2(w->width() >= w->minimumSizeHint().width() - 1,
                     qPrintable(QStringLiteral("%1 gequetscht: %2 < %3")
                                    .arg(wer).arg(w->width())
                                    .arg(w->minimumSizeHint().width())));
        }
    }
};

QTEST_MAIN(TstRttySchmal)
#include "tst_rtty_schmal.moc"
