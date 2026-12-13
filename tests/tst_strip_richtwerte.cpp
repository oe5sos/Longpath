// Richtwerte je Stufe und der Reiter, in dem sie stehen.

#include <QtTest>
#include <QLabel>
#include <QTabWidget>

#include "core/AppSettings.h"
#include "core/strip/StripChain.h"
#include "core/strip/StripCharacters.h"
#include "core/strip/StripRichtwerte.h"
#include "gui/applets/StripWindow.h"
#include "models/RadioModel.h"

using namespace Longpath;
using namespace Longpath::StripRichtwerte;
using Stage = StripChain::Stage;

class TstRichtwerte : public QObject
{
    Q_OBJECT
private slots:

    void schwelle_zu_hoch_und_passend()
    {
        StripChain c;
        c.prepare(48000.0);
        c.setStageEnabled(Stage::Gate, true);
        c.gate().setThresholdDb(-20.0f);
        Messung m;
        m.stimmeDbFs = -12.0f;
        auto z = pruefe(c, Stage::Gate, m);
        QVERIFY(!z.isEmpty());
        QCOMPARE(z.first().urteil, Urteil::ZuViel);
        QVERIFY(!z.first().tat.isEmpty());
        c.gate().setThresholdDb(-45.0f);
        z = pruefe(c, Stage::Gate, m);
        QCOMPARE(z.first().urteil, Urteil::Passt);
        QVERIFY(z.first().tat.isEmpty());
    }

    void ausgewogen_hat_die_werte_aus_dem_video()
    {
        StripChain c;
        c.prepare(48000.0);
        QVERIFY(StripCharacters::apply(c, Stage::Comp,
                                       QStringLiteral("Balanced")));
        QCOMPARE(c.comp().ratio(), 4.93f);
        QCOMPARE(c.comp().thresholdDb(), -22.9f);
        QCOMPARE(c.comp().makeupDb(), 6.0f);
        QVERIFY(c.comp().limiterEnabled());
        QCOMPARE(c.comp().limiterCeilingDb(), -3.0f);
        QVERIFY(StripCharacters::apply(c, Stage::Comp,
                                       QStringLiteral("Gentle")));
        QCOMPARE(c.comp().makeupDb(), 0.0f);
        QVERIFY(!c.comp().limiterEnabled());
    }

    void jeder_stufenreiter_zeigt_seine_werte()
    {
        RadioModel radio;
        StripChain* c = radio.stripChain();
        QVERIFY(c != nullptr);
        StripWindow fenster(&radio);
        fenster.resize(1000, 780);
        // Erst nach dem Aufbau: das Fenster spielt den gespeicherten
        // Stand ein.
        c->setStageEnabled(Stage::Gate, true);
        c->gate().setThresholdDb(-20.0f);
        c->setStageEnabled(Stage::Comp, true);

        auto* reiter = fenster.findChild<QTabWidget*>();
        auto* feld = fenster.findChild<QLabel*>(
            QStringLiteral("stripRichtwerte"));
        QVERIFY(reiter && feld);

        const auto waehle = [&](const QString& a, const QString& b) {
            for (int i = 0; i < reiter->count(); ++i) {
                if (reiter->tabText(i) == a || reiter->tabText(i) == b) {
                    reiter->setCurrentIndex(i);
                    fenster.zeigeRichtwerte();
                    return true;
                }
            }
            return false;
        };
        reiter->setCurrentIndex(0);
        fenster.zeigeRichtwerte();
        QVERIFY(feld->text().contains(QStringLiteral("Gate")));
        QVERIFY(waehle(QStringLiteral("Gate"), QStringLiteral("Gate")));
        QVERIFY(feld->text().contains(QStringLiteral("-20")));
        QVERIFY(waehle(QStringLiteral("Compressor"),
                       QStringLiteral("Kompressor")));
        QVERIFY(feld->text().contains(QStringLiteral(":1")));

        const QByteArray bild = qgetenv("RICHTWERTE_BILD");
        if (!bild.isEmpty()) {
            waehle(QStringLiteral("Gate"), QStringLiteral("Gate"));
            fenster.grab().save(QString::fromLocal8Bit(bild));
        }
    }
};

QTEST_MAIN(TstRichtwerte)
#include "tst_strip_richtwerte.moc"
