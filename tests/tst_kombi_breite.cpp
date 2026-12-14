// =================================================================
// tests/tst_kombi_breite.cpp  (Longpath)
// =================================================================
//
// Betreiber 2026-12-01, mit Bild vom schmalen „Combined 2": „alles müssen
// sich immer an die breite grundsätzlich anpassen". Auf dem Bild standen
// die Pillen mitten im Wort abgeschnitten („D Recor", „ANSCRI"); auf
// frueheren der Kiwi-Hinweis und sein Knopf.
//
// =================================================================
// Modification history (Longpath):
//   2026-12-01 — Original fuer Longpath von Martin Fischer,
//                 KI-gestuetzt ueber Anthropic Claude (Claude Code).
// =================================================================

// no-port-check: Longpath-original test file.

#include <QtTest>
#include <QLabel>
#include <QPushButton>
#include <QScrollBar>
#include <QScrollArea>
#include <QToolButton>

#include "gui/KiwiWaterfallPanel.h"
#include "gui/KiwiWaterfallStripWidget.h"
#include "gui/WindowChrome.h"
#include "gui/applets/AppletFloatingWindow.h"
#include "gui/applets/KombiApplet.h"
#include "gui/widgets/KiwiLostOverlay.h"

using namespace Longpath;

namespace {

class Probepanel : public AppletWidget
{
public:
    Probepanel(const QString& id, const QString& titel)
        : AppletWidget(nullptr, nullptr), m_id(id), m_titel(titel) {}
    QString appletId() const override    { return m_id; }
    QString appletTitle() const override { return m_titel; }
    void    syncFromModel() override     {}
private:
    QString m_id;
    QString m_titel;
};

void setzen()
{
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QCoreApplication::processEvents();
    QCoreApplication::processEvents();
}

QRect in(const QWidget* kind, const QWidget* vater)
{
    return QRect(kind->mapTo(vater, QPoint(0, 0)), kind->size());
}

QString lage(const QWidget* kind, const QWidget* vater)
{
    const QRect r = in(kind, vater);
    return QStringLiteral("%1,%2 %3x%4 in %5x%6").arg(r.x()).arg(r.y()).arg(r.width())
        .arg(r.height()).arg(vater->width()).arg(vater->height());
}

}  // namespace

class TstKombiBreite : public QObject
{
    Q_OBJECT

private slots:
    void diePillenPassenInJedeBreite_data()
    {
        QTest::addColumn<int>("breite");
        for (int b : {220, 260, 350, 700}) {
            QTest::newRow(qPrintable(QString::number(b))) << b;
        }
    }
    void diePillenPassenInJedeBreite()
    {
        QFETCH(int, breite);
        const QStringList namen{QStringLiteral("QSO Recorder"),
                                QStringLiteral("TRANSCRIPT"),
                                QStringLiteral("KIWI WATERFALLS")};
        auto* feld = new KombiApplet(nullptr, nullptr, QStringLiteral("Kombi2"));
        // Leer ins Fenster, dann fuellen -- so steht „COMBINED 2" im Kopf,
        // wie auf seinem Bild.
        AppletFloatingWindow fenster(feld, QStringLiteral("Kombi2"), -1, nullptr);
        for (const QString& n : namen) { feld->nimmAuf(new Probepanel(n, n)); }
        fenster.show();
        setzen();
        fenster.resize(breite, 400);
        setzen();
        QVERIFY2(fenster.width() <= breite,
                 qPrintable(QStringLiteral("das Fenster laeszt sich nicht auf %1 "
                                           "ziehen (%2)").arg(breite).arg(fenster.width())));

        auto* kopf = fenster.findChild<WindowTitleBar*>();
        QVERIFY(kopf);
        QWidget* reihe = feld->kopfleistenWidget();
        setzen();
        QList<QPushButton*> pillen = reihe->findChildren<QPushButton*>();
        QCOMPARE(pillen.size(), namen.size());
        QVERIFY2(kopf->rect().contains(in(reihe, kopf)),
                 qPrintable(QStringLiteral("Pillenreihe ragt aus dem Kopf: ")
                            + lage(reihe, kopf)));
        int rechts = -1;
        for (int i = 0; i < pillen.size(); ++i) {
            QPushButton* p = pillen.at(i);
            const QString name = namen.at(i);
            QVERIFY2(reihe->rect().contains(p->geometry()),
                     qPrintable(name + QStringLiteral(" ragt aus der Reihe: ")
                                + lage(p, reihe)));
            QVERIFY2(p->geometry().left() > rechts, "Pillen ueberdecken sich");
            rechts = p->geometry().right();
            const QVariant g = p->property("gezeigt");
            const QString gezeigt = g.isValid() ? g.toString() : p->text();
            QVERIFY2(!gezeigt.isEmpty() && gezeigt.at(0) == name.at(0),
                     qPrintable(name + QStringLiteral(" ist nicht erkennbar: ") + gezeigt));
            const int text = p->fontMetrics().horizontalAdvance(gezeigt);
            QVERIFY2(text <= p->width() - 6,
                     qPrintable(QStringLiteral("%1: „%2\" braucht %3, Pille %4")
                                    .arg(name, gezeigt).arg(text).arg(p->width())));
            QVERIFY2(p->toolTip().contains(name), "der volle Name fehlt im Tooltip");
            if (breite >= 700) { QCOMPARE(gezeigt, name); }
        }
    }

    void derKiwiHinweisBrichtUm_data()
    {
        QTest::addColumn<int>("breite");
        for (int b : {170, 230, 500}) {
            QTest::newRow(qPrintable(QString::number(b))) << b;
        }
    }
    void derKiwiHinweisBrichtUm()
    {
        QFETCH(int, breite);
        QWidget rahmen;
        rahmen.resize(breite, 300);
        auto* hinweis = new KiwiLostOverlay(&rahmen);
        const QString lang = QStringLiteral(
            "All KiwiSDR receiver channels are busy. Waiting for a free receiver "
            "slot; Longpath will reconnect automatically when the server reports "
            "one is available.");
        rahmen.show();
        hinweis->setGeometry(rahmen.rect());
        hinweis->setLost(QStringLiteral("Empfänger voll – wartet auf freien Platz"), lang);
        hinweis->chooseButtonForTest()->setText(QStringLiteral("Anderen Kiwi wählen"));
        // Die Breite kommt im Programm NACH dem Text.
        hinweis->resize(breite - 1, 300);
        setzen();
        auto* titel = hinweis->findChild<QLabel*>(QStringLiteral("kiwiLostTitle"));
        QPushButton* knopf = hinweis->chooseButtonForTest();
        QVERIFY(titel);
        QVERIFY2(hinweis->rect().contains(titel->geometry()), "Titel ragt hinaus");
        if (titel->fontMetrics().horizontalAdvance(titel->text()) > titel->width()) {
            QVERIFY2(titel->wordWrap(), "der Titel wird abgeschnitten");
            QVERIFY2(titel->height() >= titel->heightForWidth(titel->width()),
                     "der umgebrochene Titel hat zu wenig Hoehe");
        }
        QVERIFY2(hinweis->rect().contains(knopf->geometry()),
                 qPrintable(QStringLiteral("Knopf ragt hinaus: ") + lage(knopf, hinweis)));
        QVERIFY2(knopf->width() >= knopf->sizeHint().width(),
                 qPrintable(QStringLiteral("Knopftext abgeschnitten: %1 statt %2")
                                .arg(knopf->width()).arg(knopf->sizeHint().width())));
        // Ein Tooltip als blosser Text laeuft als eine Zeile ueber den
        // Schirm; Qt bricht nur Rich Text um.
        QVERIFY2(Qt::mightBeRichText(hinweis->toolTip()), "der Tooltip bricht nicht um");
        QVERIFY(hinweis->toolTip().contains(QStringLiteral("receiver channels")));
    }

    void dasKiwiPanelPasstInsSchmaleFeld_data()
    {
        QTest::addColumn<int>("breite");
        for (int b : {240, 300, 350, 700}) {
            QTest::newRow(qPrintable(QString::number(b))) << b;
        }
    }
    void dasKiwiPanelPasstInsSchmaleFeld()
    {
        QFETCH(int, breite);
        auto* feld = new KombiApplet(nullptr);
        AppletFloatingWindow fenster(feld, QStringLiteral("Kombi"), -1, nullptr);
        auto* kiwi = new KiwiWaterfallPanel(nullptr);
        const QString name = QStringLiteral("witikiwi.ddns.net");
        kiwi->setStripEnabled(QStringLiteral("a"), true, name);
        feld->nimmAuf(kiwi);
        fenster.show();
        fenster.resize(breite, 480);
        setzen();
        // Eine echte Zeile: dann stehen Frequenz, Pegel und Bereich im Kopf.
        kiwi->pushRow(QStringLiteral("a"), QVector<float>(256, -100.0f),
                      3'660'000.0, 3'700'000.0);
        setzen();

        auto* roll = feld->findChild<QScrollArea*>();
        QVERIFY(roll);
        QVERIFY2(kiwi->width() <= roll->viewport()->width(),
                 qPrintable(QStringLiteral("das Kiwi-Panel ist %1 breit, das Feld %2")
                                .arg(kiwi->width()).arg(roll->viewport()->width())));
        KiwiWaterfallStripWidget* streifen = kiwi->stripForTest(QStringLiteral("a"));
        QVERIFY(streifen);
        QList<QWidget*> teile;
        for (QToolButton* b : streifen->findChildren<QToolButton*>()) { teile << b; }
        for (QLabel* l : streifen->findChildren<QLabel*>()) {
            if (l->parentWidget() == streifen) { teile << l; }
        }
        for (QWidget* t : teile) {
            if (!t->isVisible()) {
                // Nur Beiwerk darf weichen, nie ein Bedienknopf.
                QVERIFY2(qobject_cast<QLabel*>(t), "ein Knopf ist verschwunden");
                continue;
            }
            const QString was = t->objectName() + QLatin1Char(' ')
                + (qobject_cast<QLabel*>(t) ? static_cast<QLabel*>(t)->text()
                                            : static_cast<QToolButton*>(t)->text());
            QVERIFY2(streifen->rect().contains(t->geometry()),
                     qPrintable(was + QStringLiteral(" ragt hinaus: ") + lage(t, streifen)));
            QVERIFY2(t->width() >= qMin(t->minimumSizeHint().width(), t->maximumWidth()),
                     qPrintable(QStringLiteral("%1 ist gequetscht: %2 statt %3")
                                    .arg(was).arg(t->width())
                                    .arg(t->minimumSizeHint().width())));
            for (QWidget* u : teile) {
                QVERIFY2(u == t || !u->isVisible() || !u->geometry().intersects(t->geometry()),
                         qPrintable(was + QStringLiteral(" liegt unter einem Nachbarn")));
            }
        }
        // Der Name: ganz oder mit Auslassung, voll im Tooltip.
        auto* beschriftung = streifen->findChild<QLabel*>(QStringLiteral("kiwiStripName"));
        if (beschriftung) {
            QVERIFY(beschriftung->fontMetrics().horizontalAdvance(beschriftung->text())
                    <= beschriftung->width());
            QVERIFY(beschriftung->text() == name || beschriftung->toolTip().contains(name));
        }
        if (breite >= 700) {
            QVERIFY(beschriftung);
            QCOMPARE(beschriftung->text(), name);
        }
    }
};

QTEST_MAIN(TstKombiBreite)
#include "tst_kombi_breite.moc"
