// no-port-check: Longpath-eigener Pruefstand.
// =================================================================
// tests/tst_rtty_ins_contestprogramm.cpp  (Longpath)
// =================================================================
//
// Ein angeklicktes Rufzeichen im RTTY-Empfangstext landet in der
// Eingabezeile des eingebetteten Contestprogramms.
//
// Betreiber: „Rufzeichen per Klick im Dekodertext ins Log bzw. in die
// Eingabezeile, Anbindung ans Contestprogramm ueber den vorhandenen Weg".
// Der Weg ist die oeffentliche Eingabezeile des Contestprogramms
// (UnifiedLogWidget::setCallsign), dieselbe wie dessen Bandmap-Klick --
// am Contestprogramm selbst aendert sich nichts.
//
// Gefahren wird die Bedienung: das Logbuch wird ueber den Haken im Menue
// geladen, der Klick geht als Mausereignis an den Empfangstext. Gesendet
// wird nichts.
//
// =================================================================
// Modification history (Longpath):
//   2026-12-01 — Original fuer Longpath von Martin Fischer (OE5SOS),
//                 KI-gestuetzt ueber Anthropic Claude (Claude Code).
// =================================================================

#include <QtTest/QtTest>

#include <QAction>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QTextCursor>

#include "ContestFenster.h"
#include "FensterFrist.h"
#include "gui/MainWindow.h"
#include "gui/applets/RttyDecoderApplet.h"

using namespace Longpath;

namespace {

// Vorbelegt wie in tst_contestfenster -- sonst oeffnet ein leeres Log
// modal seine Einstellungen.
bool belegeLogVor(const QString& ordner)
{
    bool ok = true;
    {
        QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"),
                                                    QStringLiteral("vorbelegung"));
        db.setDatabaseName(ordner + QStringLiteral("/contestprogramm.sqlite"));
        if (!db.open()) { return false; }
        QSqlQuery q(db);
        ok = q.exec(QStringLiteral("CREATE TABLE IF NOT EXISTS settings "
                                   "(key TEXT PRIMARY KEY, value TEXT)"));
        const QList<QPair<QString, QString>> werte = {
            {QStringLiteral("own_callsign"), QStringLiteral("OE5SOS")},
            {QStringLiteral("own_grid"), QStringLiteral("JN67UT")},
            {QStringLiteral("rigctld_host"), QString()},
            {QStringLiteral("rotor1_enabled"), QStringLiteral("0")},
            {QStringLiteral("rotor2_enabled"), QStringLiteral("0")},
            {QStringLiteral("esm_enabled"), QStringLiteral("0")},
            {QStringLiteral("spectrum_enabled"), QStringLiteral("0")},
        };
        for (const auto& kv : werte) {
            q.prepare(QStringLiteral("INSERT OR REPLACE INTO settings(key, value) VALUES(?, ?)"));
            q.addBindValue(kv.first);
            q.addBindValue(kv.second);
            ok = ok && q.exec();
        }
        db.close();
    }
    QSqlDatabase::removeDatabase(QStringLiteral("vorbelegung"));
    return ok;
}

bool klickeWort(QPlainTextEdit* feld, const QString& wort)
{
    const int at = feld->toPlainText().indexOf(wort);
    if (at < 0) { return false; }
    QTextCursor c(feld->document());
    c.setPosition(at + 1);
    const QPoint p = feld->cursorRect(c).center();
    QWidget* vp = feld->viewport();
    QMouseEvent runter(QEvent::MouseButtonPress, QPointF(p), vp->mapToGlobal(QPointF(p)),
                       Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QMouseEvent rauf(QEvent::MouseButtonRelease, QPointF(p), vp->mapToGlobal(QPointF(p)),
                     Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QCoreApplication::sendEvent(vp, &runter);
    QCoreApplication::sendEvent(vp, &rauf);
    return true;
}

} // namespace

class TstRttyInsContestprogramm : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_ordner;

private slots:

    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
    }

    // ── Die Bruecke allein ──────────────────────────────────────────
    void dieBrueckeSetztDasRufzeichen()
    {
        QTemporaryDir ordner;
        QVERIFY(ordner.isValid());
        qputenv("CONTESTPROGRAMM_DATA_DIR", ordner.path().toUtf8());
        QVERIFY(belegeLogVor(ordner.path()));

        ContestFenster bruecke;
        QVERIFY2(!bruecke.setzeRufzeichen(QStringLiteral("DL1ABC")),
                 "ohne Logbuch darf es nichts tun");
        QString grund;
        QVERIFY2(bruecke.oeffne(&grund), qPrintable(grund));
        QVERIFY(bruecke.setzeRufzeichen(QStringLiteral("dl1abc")));
        QCOMPARE(bruecke.rufzeichen(), QStringLiteral("DL1ABC"));
        bruecke.schliesse();
    }

    // ── Vom Klick im RTTY-Fenster bis in die Eingabezeile ───────────
    //
    // Gegenprobe: ohne die Weiterleitung im Hauptfenster bleibt die
    // Eingabezeile des Contestprogramms leer.
    void derKlickImRttyFensterFuelltDieEingabezeile()
    {
        QVERIFY(m_ordner.isValid());
        qputenv("CONTESTPROGRAMM_DATA_DIR", m_ordner.path().toUtf8());
        QVERIFY(belegeLogVor(m_ordner.path()));

        auto* fenster = new MainWindow();
        fenster->resize(1280, 800);
        fenster->show();
        QVERIFY(QTest::qWaitForWindowExposed(fenster, kFensterFrist));
        QTest::qWait(200);

        // Das Logbuch ueber den Haken im Menue laden (wie tst_cmdq_…).
        QAction* log = fenster->findChild<QAction*>(
            QStringLiteral("actContainersContestPanel_unifiedlog"));
        QVERIFY2(log, "kein Menuehaken fuer die Eingabezeile");
        log->setChecked(true);
        QTest::qWait(300);
        ContestFenster* bruecke = fenster->contestFensterForTest();
        QVERIFY2(bruecke && bruecke->istOffen(), "das Logbuch ist nicht offen");

        RttyDecoderApplet* a = fenster->rttyAppletForTest();
        QVERIFY(a);
        a->speiseTextFuerTest(QStringLiteral("CQ TEST DE OK2XYZ OK2XYZ K\n"));
        QVERIFY(klickeWort(a->textAusgabeForTest(), QStringLiteral("OK2XYZ")));
        QCOMPARE(a->callFeldForTest()->text(), QStringLiteral("OK2XYZ"));
        QCOMPARE(bruecke->rufzeichen(), QStringLiteral("OK2XYZ"));

        fenster->close();
        // Bewusst nicht geloescht, wie tst_cmdq_schliesst_das_logbuch.
    }
};

QTEST_MAIN(TstRttyInsContestprogramm)
#include "tst_rtty_ins_contestprogramm.moc"
