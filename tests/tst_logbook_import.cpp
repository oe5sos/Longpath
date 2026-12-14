// SPDX-License-Identifier: GPL-3.0-or-later
//
// Prueft das Einlesen einer ADIF-Datei ins Logbuch — am echten
// Fenster, mit einer echten Datei aus einem fremden Programm.
//
// Vorgeschichte: „logbuch leer" (2026-08-21). Der Einlese-Knopf war da
// und verdrahtet, aber ob der Weg dahinter traegt, liess sich nicht
// nachsehen — QFileDialog und QMessageBox warten auf eine Maus, und
// kein Test kam daran vorbei. Deshalb wurde der Weg aufgetrennt
// (importAdifFile + setOperatorHooks), und deshalb steht dieser Test
// hier.
//
// Die Probedatei ist absichtlich KEINE selbstgeschriebene: sie ist ein
// Ausdruck aus einem fremden Logprogramm, mit dessen Kopfzeile, dessen Feldreihenfolge und
// dessen Eigenheiten. Eine selbstgebaute Datei prueft nur, ob wir
// lesen koennen, was wir selbst schreiben.

#include <QtTest>
#include <QTimeZone>
#include <QAction>
#include <QAbstractItemModel>
#include <QDir>
#include <QFile>
#include <QPushButton>
#include <QSignalSpy>
#include <QTableWidget>
#include <QTemporaryDir>

#include "gui/LogbookWindow.h"
#include "core/AdifLog.h"
#include "FensterFrist.h"

using namespace Longpath;

namespace {

/// Ein Ausdruck aus einem fremden Logprogramm (Version 1.1.0), Feld fuer Feld wie es ihn
/// schreibt — samt der Kopfzeile ohne fuehrendes Zeichen und den
/// Feldlaengen in spitzen Klammern.
QByteArray foreignExport()
{
    return QByteArray(
        "ADIF Export from Fremdlog\n"
        "<ADIF_VER:5>3.1.4\n"
        "<PROGRAMID:8>Fremdlog\n"
        "<PROGRAMVERSION:5>1.1.0\n"
        "<EOH>\n"
        "\n"
        "<CALL:6>OE5SOS <QSO_DATE:8>20260731 <TIME_ON:6>150104 "
        "<FREQ:9>14.203700 <BAND:3>20m <MODE:3>USB <RST_SENT:2>59 "
        "<RST_RCVD:2>59 <NAME:14>Martin Fischer <COUNTRY:7>Austria <EOR>\n"
        "<CALL:6>KB2UKA <QSO_DATE:8>20260731 <TIME_ON:6>143710 "
        "<FREQ:9>14.202000 <BAND:3>20m <MODE:3>USB <RST_SENT:2>59 "
        "<RST_RCVD:2>59 <NAME:17>DOUGLAS J CERRATO <COUNTRY:13>United States "
        "<STATE:2>NY <EOR>\n"
        "<CALL:6>OE5AOO <QSO_DATE:8>20260731 <TIME_ON:6>150126 "
        "<FREQ:9>14.203700 <BAND:3>20m <MODE:3>USB <RST_SENT:2>59 "
        "<RST_RCVD:2>59 <NAME:14>Michael Wagner <COUNTRY:7>Austria <EOR>\n");
}

/// A synthetic multi-entry ADIF blob, `count` distinct QSOs, minimal but
/// valid fields. Used to exercise refreshTable() at a size where a
/// per-cell (rather than per-refresh) notification would be obvious in
/// a signal count, without needing a real operator log on disk.
QByteArray manyEntriesAdif(int count)
{
    QByteArray out = "ADIF Export from test\n<ADIF_VER:5>3.1.4\n<EOH>\n\n";
    for (int i = 0; i < count; ++i) {
        const QString call = QStringLiteral("OE5T%1").arg(i, 2, 10, QChar('0'));
        const QByteArray line = QStringLiteral(
            "<CALL:%1>%2 <QSO_DATE:8>20260101 <TIME_ON:6>%3 "
            "<FREQ:9>14.203700 <BAND:3>20m <MODE:3>USB <RST_SENT:2>59 "
            "<RST_RCVD:2>59 <NAME:4>Test <COUNTRY:7>Austria <EOR>\n")
            .arg(call.size()).arg(call)
            .arg(i, 6, 10, QChar('0')).toUtf8();
        out += line;
    }
    return out;
}

QString writeTemp(const QDir& dir, const QString& name,
                  const QByteArray& data)
{
    const QString path = dir.filePath(name);
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)) { return {}; }
    f.write(data);
    return path;
}

} // namespace

class TstLogbookImport : public QObject
{
    Q_OBJECT

private slots:
    /// Der ganze Weg: leeres Logbuch, fremde Datei, drei Verbindungen
    /// drin — und beim naechsten Oeffnen immer noch drin.
    void aForeignExportLandsInTheLog()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const QDir dir(tmp.path());

        const QString logPath = dir.filePath(QStringLiteral("mein-log.adi"));
        const QString adif = writeTemp(dir, QStringLiteral("fremd.adi"),
                                       foreignExport());
        QVERIFY(!adif.isEmpty());

        LogbookWindow w(logPath);
        QStringList said;
        w.setOperatorHooks([](const QString&) { return true; },
                           [&said](const QString& m) { said << m; });

        w.reload();
        QCOMPARE(w.entryCountForTesting(), 0);   // vorher leer

        w.importAdifFile(adif);

        QCOMPARE(w.entryCountForTesting(), 3);
        QVERIFY2(!said.isEmpty(), "Der Import sagt nicht, was er getan hat");
        QVERIFY2(said.last().contains(QStringLiteral("3")),
                 qPrintable(QStringLiteral("Meldung nennt die Zahl nicht: %1")
                                .arg(said.last())));

        // Und es steht wirklich auf der Platte, nicht nur im Fenster.
        QString err;
        const QVector<LogEntry> onDisk = AdifLog::read(logPath, &err);
        QVERIFY2(err.isEmpty(), qPrintable(err));
        QCOMPARE(onDisk.size(), 3);
    }

    /// Die Felder muessen ankommen, nicht nur die Zeilen gezaehlt werden.
    ///
    /// Eine Einlesefunktion, die drei leere Verbindungen anlegt, besteht
    /// jeden Zaehltest und ist trotzdem wertlos.
    /// Waehrend die Rueckfrage offen steht, kommt von aussen ein Kontakt ins
    /// Log (Telefon, WSJT-X) und das Fenster liest neu. Das „Ja" darf ihn
    /// nicht mit dem Stand von vor der Frage ueberschreiben (2026-12-14).
    void aContactArrivingDuringTheQuestionSurvives()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const QDir dir(tmp.path());
        const QString logPath = dir.filePath(QStringLiteral("mein-log.adi"));
        const QString adif = writeTemp(dir, QStringLiteral("fremd.adi"), foreignExport());

        LogbookWindow w(logPath);
        w.reload();
        w.setOperatorHooks([&](const QString&) {
                               LogEntry e;
                               e.call = QStringLiteral("OE1MITTE");
                               e.band = QStringLiteral("20m");
                               e.mode = QStringLiteral("SSB");
                               e.timeOn = QDateTime(QDate(2026, 12, 14), QTime(20, 0), QTimeZone::UTC);
                               QVector<LogEntry> l = AdifLog::read(logPath);
                               l << e;
                               if (!AdifLog::write(logPath, l)) { return false; }
                               w.reload();   // wie logbuchVonAussenGeaendert
                               return true;
                           },
                           [](const QString&) {});
        w.importAdifFile(adif);

        const QVector<LogEntry> onDisk = AdifLog::read(logPath);
        QCOMPARE(onDisk.size(), 4);
        bool mitte = false;
        for (const LogEntry& e : onDisk) { if (e.call == QStringLiteral("OE1MITTE")) { mitte = true; } }
        QVERIFY2(mitte, "Der Kontakt von aussen wurde vom Import ueberschrieben");
    }

    void theFieldsSurviveTheTrip()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const QDir dir(tmp.path());
        const QString logPath = dir.filePath(QStringLiteral("l.adi"));
        const QString adif = writeTemp(dir, QStringLiteral("z.adi"),
                                       foreignExport());

        LogbookWindow w(logPath);
        w.setOperatorHooks([](const QString&) { return true; },
                           [](const QString&) {});
        w.reload();
        w.importAdifFile(adif);

        QString err;
        const QVector<LogEntry> e = AdifLog::read(logPath, &err);
        QCOMPARE(e.size(), 3);

        bool foundDx = false;
        for (const LogEntry& q : e) {
            if (q.call != QLatin1String("KB2UKA")) { continue; }
            foundDx = true;
            QCOMPARE(q.band, QStringLiteral("20m"));
            QCOMPARE(q.mode, QStringLiteral("USB"));
            QCOMPARE(q.rstSent, QStringLiteral("59"));
            QVERIFY2(q.name.contains(QLatin1String("CERRATO")),
                     qPrintable(QStringLiteral("Name verloren: '%1'")
                                    .arg(q.name)));
            QVERIFY2(q.freqMHz > 14.2 && q.freqMHz < 14.21,
                     qPrintable(QStringLiteral("Frequenz falsch: %1")
                                    .arg(q.freqMHz)));
        }
        QVERIFY2(foundDx, "KB2UKA fehlt nach dem Einlesen");
    }

    /// Zweimal dieselbe Datei darf das Logbuch nicht verdoppeln.
    ///
    /// Das ist kein erfundener Fall: im Download-Ordner des Betreibers
    /// liegen fuenf Ausdrucke desselben Logprogramms, von denen drei Byte fuer Byte
    /// gleich sind.
    void importingTwiceDoesNotDouble()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const QDir dir(tmp.path());
        const QString logPath = dir.filePath(QStringLiteral("l.adi"));
        const QString a = writeTemp(dir, QStringLiteral("a.adi"), foreignExport());
        const QString b = writeTemp(dir, QStringLiteral("b.adi"), foreignExport());

        LogbookWindow w(logPath);
        QStringList said;
        w.setOperatorHooks([](const QString&) { return true; },
                           [&said](const QString& m) { said << m; });
        w.reload();
        w.importAdifFile(a);
        QCOMPARE(w.entryCountForTesting(), 3);

        w.importAdifFile(b);
        QCOMPARE(w.entryCountForTesting(), 3);
        QVERIFY2(said.last().contains(QLatin1String("already")),
                 qPrintable(QStringLiteral("Kein Hinweis auf Doppelte: %1")
                                .arg(said.last())));
    }

    /// Der Knopf muss auch erreichbar sein, nicht nur verdrahtet.
    ///
    /// Genau diese Luecke — vorhanden, verbunden, aber nicht zu
    /// erwischen — hat in dieser Sitzung schon zweimal Zeit gekostet.
    void theImportButtonCanActuallyBeReached()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        LogbookWindow w(QDir(tmp.path()).filePath(QStringLiteral("l.adi")));
        w.resize(1100, 700);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w, kFensterFrist));

        // Seit 2026-11-12 hinter dem Zahnrad der Titelleiste: der Eintrag
        // muss da und an, das Zahnrad zu sehen und im Fenster sein.
        auto* eintrag = w.findChild<QAction*>(QStringLiteral("logbookImportAction"));
        QVERIFY2(eintrag && eintrag->isEnabled(), "Kein Einlese-Eintrag hinter dem Zahnrad");
        QPushButton* imp = nullptr;
        for (QPushButton* b : w.findChildren<QPushButton*>()) {
            if (b->text() == QStringLiteral("⚙")) { imp = b; break; }
        }
        QVERIFY2(imp, "Kein Zahnrad im Logbuch");
        QVERIFY2(imp->isVisible(), "Das Zahnrad ist nicht zu sehen");
        QVERIFY2(imp->isEnabled(), "Das Zahnrad ist tot");

        // Und er liegt im Fenster, nicht rechts daneben abgeschnitten.
        const QPoint tl = imp->mapTo(&w, QPoint(0, 0));
        const QRect inWindow(tl, imp->size());
        QVERIFY2(w.rect().contains(inWindow),
                 qPrintable(QStringLiteral(
                     "Knopf liegt ausserhalb: %1,%2 %3x%4 im Fenster %5x%6")
                     .arg(inWindow.x()).arg(inWindow.y())
                     .arg(inWindow.width()).arg(inWindow.height())
                     .arg(w.width()).arg(w.height())));
    }

    /// Bug fix 2026-09-07 regression: refreshTable() used to fire one
    /// dataChanged signal per cell (setItem() x ColumnCount x row count).
    /// On macOS, with any accessibility observer attached (VoiceOver,
    /// remote-control software, or a11y-based automation), Qt's cocoa
    /// bridge re-walks and reallocates the WHOLE table's accessible
    /// element array on every single one of those -- confirmed live via
    /// a heap snapshot showing 164 million live QMacAccessibilityElement
    /// instances (~10 GB) after opening a moderately-sized log table,
    /// which eventually forced macOS to freeze or kill the process. The
    /// fix blocks the model's signals for the whole bulk-population loop
    /// and posts exactly one accessibility DataChanged event afterward.
    /// This test can't attach a real accessibility observer (that needs
    /// the actual macOS AX API), but it CAN assert the mechanism the fix
    /// relies on: importing many entries must not flood dataChanged.
    void importingManyEntriesDoesNotFloodDataChanged()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const QDir dir(tmp.path());
        const QString logPath = dir.filePath(QStringLiteral("l.adi"));
        constexpr int kEntries = 60;
        const QString adif = writeTemp(dir, QStringLiteral("many.adi"),
                                       manyEntriesAdif(kEntries));
        QVERIFY(!adif.isEmpty());

        LogbookWindow w(logPath);
        w.setOperatorHooks([](const QString&) { return true; },
                           [](const QString&) {});
        w.reload();

        QTableWidget* table = w.findChild<QTableWidget*>(QStringLiteral("logbookTable"));
        QVERIFY2(table, "Kein QTableWidget im Logbuch-Fenster");
        QAbstractItemModel* model = table->model();
        QVERIFY(model);

        QSignalSpy dataChangedSpy(model, &QAbstractItemModel::dataChanged);

        w.importAdifFile(adif);

        QCOMPARE(w.entryCountForTesting(), kEntries);
        QCOMPARE(table->rowCount(), kEntries);
        // The regression: before the fix, this was one per cell (up to
        // kEntries * ColumnCount == 960). Blocked during the bulk build,
        // it must be exactly 0 -- the single notification afterward is a
        // QAccessibleEvent, not a QAbstractItemModel::dataChanged signal.
        QCOMPARE(dataChangedSpy.count(), 0);

        // And the data really landed despite the blocked signals --
        // paintEvent reads the model directly, but let's not just trust
        // that; check actual cell content survived the bulk build.
        bool foundLast = false;
        for (int row = 0; row < table->rowCount(); ++row) {
            QTableWidgetItem* item = table->item(row, /*ColCall=*/2);
            if (item && item->text() == QStringLiteral("OE5T59")) {
                foundLast = true;
                break;
            }
        }
        QVERIFY2(foundLast, "Letzter importierter Ruf fehlt in der Tabelle");
    }
};

QTEST_MAIN(TstLogbookImport)
#include "tst_logbook_import.moc"
