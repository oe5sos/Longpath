// no-port-check: Longpath-original test file.
// =================================================================
// tests/tst_plugin_auswahl_bleibt.cpp  (Longpath)
// =================================================================
// „kann keine auswählen."
//
// Die beiden Auswahllisten der Einschübe wurden nur IM Suchlauf
// gefüllt, und der läuft genau einmal. Bei jedem Profilwechsel baut
// das Fenster seine Reiter neu — die Einschubseite bekommt dann zwei
// frische, LEERE Listen, während der Kachelkatalog darunter aus dem
// Zwischenspeicher wieder voll war. Unten standen alle Plugins, oben
// war nichts auszuwählen.
//
// Geprüft wird deshalb genau diese Reihenfolge: suchen, Reiter
// umbauen, und danach muss in den Listen noch etwas stehen.
//
// Modification history (Longpath):
//   2026-10-10 — Original fuer Longpath von Martin Fischer,
//                 KI-gestuetzt ueber Anthropic Claude (Claude Code).
// =================================================================

#include <QtTest>
#include <QComboBox>
#include <QScrollArea>
#include <QScrollBar>
#include <QSlider>
#include <QWheelEvent>

#include "core/strip/StripChain.h"
#include "gui/applets/StripWindow.h"
#include "core/strip/AudioPlugin.h"
#include "models/RadioModel.h"

using namespace Longpath;

// Ein Nichts-Plugin mit einem Regler, den man von aussen verstellen kann.
class EinRegler final : public AudioPlugin {
public:
    PluginDescriptor descriptor() const override
    {
        PluginDescriptor d;
        d.identifier = QStringLiteral("test:einregler");
        d.name = QStringLiteral("EinRegler");
        d.format = QStringLiteral("TEST");
        return d;
    }
    bool prepare(double, int) override { return true; }
    void processMono(float*, int) noexcept override {}
    void reset() noexcept override {}
    QVector<PluginParameter> parameters() const override
    {
        PluginParameter p;
        p.id = 7;
        p.name = QStringLiteral("Wert");
        p.minValue = 0.0f;
        p.maxValue = 10.0f;
        return {p};
    }
    float parameterValue(quint32) const override { return wert; }
    void  setParameterValue(quint32, float v) override { wert = v; }

    float wert{2.0f};
};

static void dreheRad(QWidget* w)
{
    const QPointF mitte = w->rect().center();
    QWheelEvent ev(mitte, w->mapToGlobal(mitte), QPoint(), QPoint(0, -240),
                   Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent(w, &ev);
}

class TstPluginAuswahlBleibt : public QObject {
    Q_OBJECT

private:
    // Die Auswahlfelder der Einschübe erkennt man daran, dass ihr
    // erster Eintrag der leere Platz ist.
    static QList<QComboBox*> einschubFelder(QWidget* w)
    {
        QList<QComboBox*> l;
        for (QComboBox* c : w->findChildren<QComboBox*>()) {
            if (c->count() > 0 && c->itemData(0).toString().isEmpty()
                && c->itemText(0).contains(QStringLiteral("leer"))) {
                l << c;
            }
        }
        return l;
    }

private slots:
    // Beim Scrollen verstellten sich Regler und Listen unbemerkt
    // (2026-12-13). Das Rad gehoert der Seite, nicht dem Regler.
    void theWheelScrollsThePageAndLeavesControlsAlone()
    {
        RadioModel model;
        StripWindow w(&model, nullptr);
        w.resize(900, 500);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));

        int regler = 0, listen = 0;
        for (QSlider* sl : w.findChildren<QSlider*>()) {
            if (sl->maximum() <= sl->minimum()) { continue; }
            sl->setValue((sl->minimum() + sl->maximum()) / 2);
            const int vorher = sl->value();
            dreheRad(sl);
            QCOMPARE(sl->value(), vorher);
            ++regler;
        }
        for (QComboBox* c : w.findChildren<QComboBox*>()) {
            if (c->count() < 2) { continue; }
            c->setCurrentIndex(0);
            dreheRad(c);
            QCOMPARE(c->currentIndex(), 0);
            ++listen;
        }
        QVERIFY(regler > 3);
        QVERIFY(listen > 1);
    }

    // Aendert das Plugin einen Wert selbst (eigenes Fenster), zieht
    // der Regler nach.
    void thePluginSliderFollowsThePlugin()
    {
        RadioModel model;
        auto eigen = std::make_unique<EinRegler>();
        EinRegler* plugin = eigen.get();
        // Erst das Fenster: beim Aufbau stellt es den gespeicherten
        // Stand wieder her und raeumt den Einschub sonst leer.
        StripWindow w(&model, nullptr);
        model.stripChain()->setInsertPlugin(0, std::move(eigen));
        w.rebuildTabsForTest();
        w.scanPluginsForTest();

        const auto finde = [&w]() -> QSlider* {
            return w.findChild<QSlider*>(QStringLiteral("insertParam0"));
        };
        QTRY_VERIFY(finde() != nullptr);
        QSlider* sl = finde();
        QCOMPARE(sl->value(), 200);

        plugin->wert = 8.0f;
        QTRY_COMPARE(finde()->value(), 800);
        QCOMPARE(plugin->wert, 8.0f);   // nicht zurueckgeschrieben
    }

    void theListsSurviveARebuild()
    {
        StripWindow w(nullptr, nullptr);
        w.resize(1200, 800);

        // Suchen wie beim Aufschlagen des Reiters.
        w.scanPluginsForTest();
        const auto vorher = einschubFelder(&w);
        if (vorher.isEmpty() || vorher.first()->count() <= 1) {
            QSKIP("auf diesem Rechner wurde kein Plugin gefunden");
        }
        const int hatte = vorher.first()->count();

        // Ein Profilwechsel baut die Reiter neu.
        w.rebuildTabsForTest();

        const auto nachher = einschubFelder(&w);
        QVERIFY2(!nachher.isEmpty(),
                 "nach dem Umbau gibt es die Auswahlfelder nicht mehr");
        QVERIFY2(nachher.first()->count() == hatte,
                 qPrintable(QStringLiteral("vorher %1 Einträge, nachher %2 "
                                           "-- die Liste ist leergelaufen")
                                .arg(hatte).arg(nachher.first()->count())));
    }
};

QTEST_MAIN(TstPluginAuswahlBleibt)
#include "tst_plugin_auswahl_bleibt.moc"
