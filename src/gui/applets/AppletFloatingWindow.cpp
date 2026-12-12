// =================================================================
// src/gui/applets/AppletFloatingWindow.cpp  (Longpath)
// =================================================================
// Siehe AppletFloatingWindow.h für Zweck, Eigentum und Geometrie.
// =================================================================

#include "gui/applets/AppletFloatingWindow.h"

#include "gui/StyleConstants.h"
#include "gui/widgets/GuardedScrollArea.h"
#include "gui/FramelessMoveHelper.h"
#include "gui/FramelessResizer.h"
#include "gui/MacFloatingWindowBehavior.h"
#include "gui/WindowChrome.h"
#include "gui/WindowPlacement.h"
#include "gui/applets/AppletWidget.h"
#include "gui/applets/AppletFensterMasse.h"

#include <QCloseEvent>
#include <QDebug>
#include <QPainter>
#include <QMoveEvent>
#include <QResizeEvent>
#include <QTimer>
#include <QScreen>
#include <QScrollArea>
#include <QVBoxLayout>

namespace Longpath {

// ── Klick holt nach vorne (2026-11-01) ─────────────────────────────
//
// Betreiber: „und wenn ich auf ein panel klicke soll es schon in der
// vordergrund gelange". Unsere Fenster sind rahmenlos; das System
// hebt sie darum nicht von selbst, wenn man irgendwo hineinklickt --
// nur die Kopfleiste tat es beim Ziehen.
//
// Ein Filter auf dem Fenster selbst: jeder Druck darin hebt es, und
// das Ereignis laeuft unveraendert weiter zu dem, was darunter liegt.
namespace {
class NachVorneBeiKlick : public QObject {
public:
    explicit NachVorneBeiKlick(QWidget* fenster)
        : QObject(fenster), m_fenster(fenster)
    {
        if (qApp) { qApp->installEventFilter(this); }
    }
protected:
    bool eventFilter(QObject* ziel, QEvent* ev) override
    {
        // AUF DER ANWENDUNG, nicht auf dem Fenster: ein Mausdruck
        // geht an das Kind, das darunter liegt, und ein Filter am
        // Fenster saehe ihn nie. Darum hier jeden Druck sehen und
        // fragen, ob er zu uns gehoert.
        if (ev->type() != QEvent::MouseButtonPress || !m_fenster) {
            return false;
        }
        auto* w = qobject_cast<QWidget*>(ziel);
        if (w && (w == m_fenster || m_fenster->isAncestorOf(w))) {
            m_fenster->raise();
        }
        return false;   // nie schlucken
    }
private:
    QPointer<QWidget> m_fenster;
};
}  // namespace


AppletFloatingWindow::AppletFloatingWindow(AppletWidget* applet,
                                           const QString& panelId,
                                           int dockIndex, QWidget* parent)
    // Qt::Tool statt Qt::Window: auf macOS ein NSPanel mit der
    // Sammelregel „FullScreenAuxiliary" — es schwebt ueber einem
    // Elternfenster im Vollbild, statt in dessen Flaeche einzuziehen.
    // Siehe die ausfuehrliche Begruendung in PanFloatingWindow.cpp.
    : QWidget(parent, Qt::Tool)
    , m_applet(applet)
    , m_panelId(panelId)
    , m_dockIndex(dockIndex)
{
    setWindowTitle(applet ? applet->appletTitle()
                          : QStringLiteral("Longpath"));
    // Glas & Tiefe (2026-09-17): die Platte ist ein Verlauf, oben hell,
    // unten dunkel, mit feinem Rahmen. Die Applets darin sind
    // durchsichtig (ihre Boedies setzen kein kPanelBg mehr), sonst
    // deckte ein flaches Grau den Verlauf wieder zu. WA_StyledBackground
    // ausdruecklich: ein blosses QWidget malt seinen Stylesheet-Grund
    // sonst nicht selbst, und bisher war es der opake Body, der ihn
    // vortaeuschte.
    // Der Grund wird in paintEvent() gemalt, nicht per Stylesheet: der
    // alte Selektor "AppletFloatingWindow { … }" hat NIE gegriffen
    // (Klasse im Namensraum) — was man als Fenstergrund sah, war der
    // opake Body des Applets — und auch ein objectName-Selektor blieb
    // an diesem rahmenlosen Top-Level-Fenster auf dem Werkzeug-Blatt
    // (tst_tx_entwurf_sheet platte) ohne Wirkung. Ein eigenes
    // paintEvent ist an keiner Selektor-Feinheit interessiert.
    setObjectName(QStringLiteral("appletFloatingWindow"));
    m_createdAt.start();

    auto* lay = new QVBoxLayout(this);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(0);

    // Die eigene Titelleiste. Sie ersetzt die des Betriebssystems, die
    // wir gleich abschalten, und ist der Griff fuer das ganze Fenster.
    m_titleBar = new WindowTitleBar(
        applet ? applet->appletTitle() : QStringLiteral("Longpath"), this);
    // × heisst andocken -- DIREKT, nicht ueber close(): seit dem
    // 2026-09-17 dockt ein QCloseEvent nie mehr (siehe closeEvent()),
    // weil es nur noch vom System kommt. Der Knopf ist die Absicht des
    // Bedienenden und geht denselben Weg wie der Pfeil.
    connect(m_titleBar, &WindowTitleBar::closeRequested, this, [this]() {
        emit dockRequested(appletId());
    });
    // Bringt das Applet ein Bedienteil fuer die Kopfleiste mit, liegt
    // es hier genauso wie in der Spalte -- ein Applet hat zwei
    // Gehaeuse (2026-11-01, zweimal die Falle).
    if (applet) {
        if (QWidget* kopf = applet->kopfleistenWidget()) {
            m_titleBar->setKopfWidget(kopf);
        }
    }
    // Wo das Fenster losgelassen wurde -- fuer das Kombi-Feld
    // (2026-11-01). Hier wird nichts entschieden, nur weitergereicht:
    // welche Felder es gibt, weiss das Hauptfenster.
    // Haengt sich selbst an die Anwendung (siehe oben).
    new NachVorneBeiKlick(this);
    connect(m_titleBar, &WindowTitleBar::zugEndeBei, this,
            [this](const QPoint& wo) { emit abgelegtBei(wo); });
    connect(m_titleBar, &WindowTitleBar::dockRequested, this, [this]() {
        // ── Der Knopf, der zufaellig genau dort landet ────────────────
        //
        // Betreiber 2026-08-30: "frequenzwindow laesst sich nicht
        // ordentlich abheften, springt immer." Ursache: dieses Fenster
        // erscheint exakt dort, wo eben noch die Spaltenzeile mit dem
        // ↗-Knopf stand (detachApplet() setzt es bewusst dorthin, siehe
        // MainWindow.cpp "pickedUpAt" — Absicht, nicht Zufall). Beide
        // Kopfleisten reihen ihre Knoepfe rechtsbuendig auf: der ↗ in
        // der Spalte ist der zweite von rechts (neben ✕), und der ↙
        // hier im neuen Fenster ist ES AUCH (neben ✕, mit dem
        // Schloss davor). Beide Fenster sind ungefaehr gleich breit,
        // also faellt ein zweiter Klick an derselben Bildschirmstelle
        // — instinktiv, wenn vom Abloesen selbst nichts zu sehen war —
        // direkt auf diesen Knopf und dockt sofort wieder an.
        //
        // Die kurze Sperrfrist aendert am Knopf selbst nichts (Design
        // bleibt Sache des Betreibers), sie schluckt nur den einen
        // Klick, der noch zum alten Gestus gehoert.
        if (m_createdAt.isValid() && m_createdAt.elapsed() < kDockGuardMs) {
            return;
        }
        emit dockRequested(appletId());
    });
    // ── Die Optionen auch im schwebenden Fenster (2026-10-31) ───────
    //
    // Betreiber, mit Bildschirmfoto: „bei der frequenz noch immer
    // keine optionen". Das Zahnrad zeichnete bis heute NUR
    // `GridCellWidget`, also die Applet-Spalte. Wer ein Panel
    // herauszieht, verlor damit den Zugang zu seinen eigenen
    // Einstellungen -- bei ihm stehen Frequenz, SWR und S-Meter alle
    // als schwebende Fenster.
    //
    // Dieselbe Bedingung wie in der Spalte (`GridCellWidget.cpp:235`):
    // nur wer `hasExtendedSettings()` meldet, bekommt den Knopf.
    if (applet && applet->hasExtendedSettings()) {
        m_titleBar->setOptionsVisible(true);
        connect(m_titleBar, &WindowTitleBar::optionsRequested, this,
                [applet]() { applet->openExtendedSettings(); });
    }

    m_titleBar->setLockKey(QStringLiteral("Applet_%1").arg(panelId));
    lay->addWidget(m_titleBar);

    if (applet) {
        // ── Der Inhalt kommt in einen Rollbereich ───────────────────
        //
        // Sonst bestimmt die Mindestgroesse des Applets die des
        // Fensters, und bei den groesseren Applets heisst das:
        // bildschirmfuellend. Der Betreiber am 2026-08-20, nachdem ich
        // es schon einmal falsch repariert hatte: „es geht immer ein
        // neues fenster bildschirm fuellend auf, dass ist falsch".
        //
        // Mein erster Anlauf setzte nur minimumHeight(0) auf dem
        // Applet. Das half beim RX-Applet (300x368 gemessen) und half
        // nicht bei den anderen, weil deren Anordnung die Untergrenze
        // aus ihren KINDERN zieht — die bleibt.
        //
        // Ein Rollbereich schneidet diese Kette durch: er hat selbst
        // fast keine Untergrenze, und was nicht hineinpasst, wird
        // gerollt statt das Fenster aufzuziehen. Dieselbe Loesung, die
        // die Applet-Spalte schon benutzt.
        applet->setParent(this);
        applet->show();

        m_scroll = new GuardedScrollArea(this);
        m_scroll->setWidgetResizable(true);
        m_scroll->setFrameShape(QFrame::NoFrame);
        m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        m_scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        // Durchsichtig, samt Viewport: sonst deckt der Rollbereich die
        // Platte (paintEvent) mit seinem Palettengrund zu. Auf dem
        // Werkzeug-Blatt war das Fenster deshalb hell, obwohl Verlauf
        // und Rahmen laengst gemalt wurden — sie lagen DARUNTER.
        m_scroll->setStyleSheet(QStringLiteral(
            "QScrollArea { background: transparent; border: none; }"));
        m_scroll->viewport()->setAutoFillBackground(false);
        m_scroll->setWidget(applet);
        applet->setAutoFillBackground(false);
        lay->addWidget(m_scroll);
    }
    // ── Die Untergrenze kommt vom Inhalt (2026-11-12) ───────────────
    //
    // Betreiber, mit Bild: „ich habe das fenster kleiner gezogen, hier
    // sollten dann alle fenster auch kleiner werden". Hier stand fest
    // kAppletPanelW (260) -- die Breite der Applet-SPALTE, nicht die
    // eines Instruments. Frequenz, SWR und S-Meter sind ~269 breit und
    // konnten darum beim Verkleinern des Hauptfensters (#425) nicht
    // mitgehen; ihre Lage rueckte im Verhaeltnis zusammen, ihre
    // Groesse nicht, und sie schoben sich unter Bandfilter und
    // Panadapter. Jetzt: was der Inhalt selbst mindestens braucht,
    // hoechstens aber die alten 260 und nie unter 120.
    {
        constexpr int kUntergrenze = 120;
        const int inhalt = applet
            ? applet->minimumSizeHint().width() + 4
            : Style::kAppletPanelW;
        setMinimumWidth(qBound(kUntergrenze, inhalt, Style::kAppletPanelW));
    }

    // ── Ziehen und Groessenaendern, wie bei AetherSDR ────────────────
    //
    // Der Betreiber, sinngemaess zum zehnten Mal am 2026-08-20: „jedes
    // Fenster muss sich an der oberen Leiste ueberall hinschieben
    // lassen, und unten rechts muss ein Griff sein, mit dem ich es
    // groesser und kleiner ziehen kann."
    //
    // Bis heute hing hier ein gewoehnliches Qt::Window mit dem Rahmen
    // des Betriebssystems. Das laesst sich zwar schieben, sieht aber
    // aus wie ein fremdes Fenster und hat oben eine graue Leiste, die
    // nicht zum Programm gehoert.
    //
    // AetherSDR macht es rahmenlos und legt zwei Helfer darunter, die
    // wir am 2026-08-20 portiert haben:
    //   FramelessMoveHelper  — Ziehen an einer Handhabe (hier: die
    //                          Titelleiste des Applets)
    //   FramelessResizer     — Groessenaendern an ALLEN Kanten und
    //                          Ecken, unten rechts eingeschlossen
    //
    // topMoveReserve == kTitleBarH: der obere Streifen gehoert dem
    // Ziehen, nicht dem Groessenaendern. Ohne das schnappt der Resizer
    // den Griff weg, und das Fenster laesst sich nicht mehr bewegen —
    // AetherSDR hat das als #4266 gelernt.
    setWindowFlags(windowFlags() | Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground, false);
    FramelessResizer::install(this, 6, m_titleBar->height());
    attachResizeGrip(this);

    m_settleTimer = new QTimer(this);
    m_settleTimer->setSingleShot(true);
    m_settleTimer->setInterval(kSettleMs);
    connect(m_settleTimer, &QTimer::timeout, this, [this]() {
        // Die Groesse merken, sobald die Geste still steht. Nicht je
        // Bildpunkt: `kSettleMs` sorgt dafuer, dass ein Zug ueber den
        // halben Schirm EINE Ablage erzeugt und nicht hundert.
        //
        // Nur sichtbar und nur ueber der Untergrenze -- beim Andocken
        // faellt das Fenster kurz auf fast nichts zusammen, und
        // `resizeEvent` feuert dabei mit.
        if (isVisible()) {
            AppletFensterMasse::merke(m_panelId, size());
        }
        emit geometrySettled(appletId());
    });

    // Betreiber, wiederholt gemeldet: dieses Fenster blieb im nativen
    // Vollbild auf dem alten Space zurueck, statt mit dem Hauptfenster
    // zu wandern -- der "FullScreenAuxiliary"-Kommentar oben an
    // Qt::Tool war nie mehr als eine Annahme, siehe
    // MacFloatingWindowBehavior.h.
    enableFullScreenAuxiliaryBehavior(this);
}

void AppletFloatingWindow::applyDefaultSize()
{
    if (m_sizedOnce) { return; }   // wer nachher zieht, darf es behalten
    m_sizedOnce = true;

    // Der Rollbereich hat selbst kaum eine Untergrenze; hier wird nur
    // noch festgelegt, wie klein das Fenster von Hand werden darf.
    setMinimumHeight(m_titleBar ? m_titleBar->height() + 60 : 80);

    // ── Was der Betreiber zuletzt gezogen hat (2026-10-30) ──────
    //
    // Vor allem anderen. Eine Groesse, die er selbst gewaehlt hat,
    // schlaegt jede Rechnung aus `sizeHint()` -- er hat das Fenster
    // gesehen, die Rechnung nicht.
    //
    // Betreiber: „ich wuerde gerne, wenn ich ft8 klicke, dass fenster
    // groesser haben. besser waere vielleicht die groesse der letzen
    // veraenderung zu speichern?"
    //
    // Das Layoutprofil kann das auch, aber erst ab dem ZWEITEN Mal:
    // beim ersten Abloesen steht dort noch nichts, und dann rechnet
    // der Block darunter. Siehe AppletFensterMasse.h.
    if (const QSize gemerkt = AppletFensterMasse::gemerkt(m_panelId);
        gemerkt.isValid()) {
        // Nie kleiner als das, was der Inhalt selbst als Untergrenze nennt
        // (sonst bleibt ein einmal winzig gezogenes Fenster winzig).
        QSize size = gemerkt;
        if (m_applet) {
            const QSize floor = m_applet->minimumSizeHint();
            const int barH2 = m_titleBar ? m_titleBar->height() : 0;
            size.setWidth(qMax(size.width(), floor.width() + 4));
            size.setHeight(qMax(size.height(), floor.height() + barH2));
        }
        resize(size);
        return;
    }

    // Die Wunschgroesse ist die des Inhalts — aber gedeckelt. Ein
    // abgeloestes Applet ist ein Werkzeug neben der Konsole, kein
    // zweiter Vollbild.
    const int barH = m_titleBar ? m_titleBar->height() : 0;
    QSize want(Style::kAppletPanelW + 40,
               qMax(160, m_applet ? m_applet->sizeHint().height() + barH
                                  : 240));
    if (m_applet) {
        want.setWidth(qMax(want.width(), m_applet->sizeHint().width() + 4));
    }
    if (QScreen* sc = screen()) {
        const QSize avail = sc->availableSize();
        want.setWidth (qMin(want.width(),  avail.width()  - 80));
        // Hoechstens zwei Drittel des Schirms: ein abgeloestes Applet
        // ist ein Werkzeug neben der Konsole, kein zweiter Vollbild.
        want.setHeight(qMin(want.height(), (avail.height() * 2) / 3));
        want.setWidth (qMin(want.width(),  (avail.width()  * 1) / 2));
    }
    resize(want);
}

AppletFloatingWindow::~AppletFloatingWindow() = default;

bool AppletFloatingWindow::istBriefmarke(const QSize& s) const
{
    // Dieselbe Regel wie in MainWindow::detachApplet: deutlich unter dem,
    // was der Inhalt mindestens braucht.
    if (!m_applet) { return false; }
    const QSize inhalt = m_applet->minimumSizeHint();
    const int kopf = m_titleBar ? m_titleBar->height() : 22;
    return s.height() < inhalt.height() / 2 + kopf
        || s.width() < (inhalt.width() * 3) / 4;
}

void AppletFloatingWindow::stelleLetzteGuteHer()
{
    if (!istBriefmarke(size())) { return; }
    if (m_letzteGute.isValid() && !istBriefmarke(m_letzteGute.size())) {
        setGeometry(m_letzteGute);
        return;
    }
    // Nichts Gutes bekannt: die Startgroesse (gemerkt oder gerechnet).
    m_sizedOnce = false;
    applyDefaultSize();
}

void AppletFloatingWindow::showEvent(QShowEvent* ev)
{
    QWidget::showEvent(ev);
    // ── Keine Briefmarke beim Zeigen (2026-12-01) ────────────────────
    //
    // Siehe setzeSollRechteck(). Unter Cocoa schrumpft ein natives Fenster
    // beim show() spontan, und das teils erst NACH diesem Ereignis -- also
    // gleich und nach einem Umlauf. Nur eine Briefmarke wird angefasst;
    // was der Betreiber gezogen hat, bleibt.
    stelleLetzteGuteHer();
    QTimer::singleShot(0, this, [this]() {
        if (isVisible()) { stelleLetzteGuteHer(); }
    });
}


AppletWidget* AppletFloatingWindow::releaseApplet()
{
    AppletWidget* a = m_applet.data();
    if (!a) { return nullptr; }
    // Aus dem Behaelter UND aus der Elternschaft. Nur zu entnehmen
    // liesse das Applet Kind dieses Fensters — es stürbe mit ihm, und
    // der Aufrufer hielte einen baumelnden Zeiger auf etwas, das er
    // gerade zurückbekommen zu haben glaubt.
    //
    // takeWidget(), nicht removeWidget(): seit dem 2026-08-20 haengt
    // das Applet in einem QScrollArea (siehe Baukasten), und ein
    // Rollbereich BESITZT sein Widget. layout()->removeWidget(a)
    // fuende es dort gar nicht — das Applet bliebe Kind des
    // Rollbereichs und stuerbe beim deleteLater des Fensters, mitten
    // im Andocken.
    if (m_scroll && m_scroll->widget() == a) {
        m_scroll->takeWidget();          // gibt die Elternschaft ab
    } else if (layout()) {
        layout()->removeWidget(a);
    }
    a->setParent(nullptr);
    m_applet.clear();
    return a;
}

void AppletFloatingWindow::closeEvent(QCloseEvent* ev)
{
    // ── Ein Schliess-EREIGNIS dockt NIE an ──────────────────────────
    //
    // Der Betreiber am 2026-09-17, zum wiederholten Mal: "profile
    // bleiben wieder nicht automatisch gespeichert!!!!!" Die Logs des
    // Tages: gestartet mit 6 schwebenden Applets, beim Beenden 4
    // gesichert; gestartet mit 4, beim Beenden 1 -- und zwischendrin
    // kein Profilwechsel, kein Andock-Klick, nichts.
    //
    // Hier stand "Schliessen HEISST andocken" (emit dockRequested).
    // Das war fuer den ×-Knopf gedacht -- der geht aber laengst
    // ueber WindowTitleBar::closeRequested direkt an dockRequested
    // und NICHT ueber close(). Ein QCloseEvent erreicht dieses
    // rahmenlose Fenster nur noch vom SYSTEM: beim Beenden ueber Dock
    // oder Apfelmenue (closeAllWindows) oder als macOS-Nebenwirkung
    // eines Vollbild-/Space-Wechsels. Und Qt garantiert nicht, dass
    // MainWindow::closeEvent (setzt m_shuttingDown, nimmt das Profil
    // auf) VOR diesen Ereignissen laeuft -- siehe die Quit-Aktion in
    // MainWindow (2026-08-30, "habe ich gemacht, leider nein"). Kam
    // ein schwebendes Fenster zuerst dran, dockte es sich an, rief
    // captureIntoCurrent()+save() und die Aufnahme beim Beenden sah
    // ein Applet weniger. Je nach Reihenfolge ein anderes: genau das
    // Schrumpfen von Sitzung zu Sitzung.
    //
    // Darum: annehmen, nie andocken. Beim Beenden stirbt das Fenster
    // ohnehin mit dem Programm, und das Profil behaelt es als
    // schwebend -- das ist der Stand, den der Betreiber gesehen hat.
    // Ein System-Schliessen mitten im Betrieb (falls es das gibt)
    // versteckt das Fenster nur; es bleibt in m_floatingApplets, das
    // Profil bleibt richtig, und der Auswaehler (+) zeigt es wieder.
    // Die Zeile darunter sagt im Log, wann und woher es kam.
    // INFO, nicht Warnung (2026-10-04): die Zeile sagt, WANN und WOHER
    // ein Schliessen kam -- das ist Auskunft, kein Fehler. In Martins
    // Betriebslogs kommt sie nur beim Beenden, und dort gehoert sie hin.
    // Als Warnung stellte sie zusammen mit den Profil-Schrittmarken den
    // groessten Teil der Warnungen einer voellig gesunden Sitzung, und
    // genau darin ist mir am 2026-10-03 die echte Warnung ueber die
    // Dienstguete des Sende-Fadens fast durchgerutscht.
    qInfo() << "[AppletFloatClose]" << appletId()
            << "spontaneous=" << ev->spontaneous()
            << "-- nicht angedockt, siehe closeEvent()";

    // Vor dem Weggehen durchschreiben: der Zug, dem sofort das
    // Schliessen folgt, darf nicht in der Wartezeit hängen bleiben.
    if (m_settleTimer && m_settleTimer->isActive()) {
        m_settleTimer->stop();
        emit geometrySettled(appletId());
    }
    ev->accept();
}

void AppletFloatingWindow::moveEvent(QMoveEvent* ev)
{
    QWidget::moveEvent(ev);
    scheduleGeometryReport();
    // Betreiber 2026-09-02: schwebende Fenster sollen zueinander
    // fluchten. Gedaempft (siehe WindowPlacement.h) -- ein direktes
    // Runden hier wuerde gegen das native Ziehen kaempfen.
    snapToGridAfterSettle(this);
    // Den Schutzrahmen zeigen, solange gezogen wird
    // (2026-10-14). Siehe setzeZugmelder() in WindowPlacement.h --
    // ein Melder statt eines globalen Ereignisfilters.
    meldeZug(this);
}

void AppletFloatingWindow::resizeEvent(QResizeEvent* ev)
{
    QWidget::resizeEvent(ev);
    // Die letzte gute Geometrie mitfuehren (2026-12-01, siehe
    // stelleLetzteGuteHer) -- auch verborgen: das Layoutprofil setzt sie
    // beim Start in einem nachgezogenen Schritt, solange das Fenster noch
    // nicht gezeigt ist. Eine Briefmarke wird nie gemerkt.
    if (!istBriefmarke(size())) { m_letzteGute = geometry(); }
    scheduleGeometryReport();
    // Raster auch fuer die Groesse (2026-09-26): alle vier Kanten, siehe
    // WindowPlacement.h snappedFrameRect.
    snapToGridAfterSettle(this);
    // Den Schutzrahmen zeigen, solange gezogen wird
    // (2026-10-14). Siehe setzeZugmelder() in WindowPlacement.h --
    // ein Melder statt eines globalen Ereignisfilters.
    meldeZug(this);
}

void AppletFloatingWindow::paintEvent(QPaintEvent*)
{
    // Glas & Tiefe (2026-09-17): die Platte — Verlauf von oben hell
    // nach unten dunkel, feiner Rahmen. Dieselbe Platte wie eine
    // gedockte Zelle (GridCellWidget); die Applets darin sind
    // durchsichtig, damit sie durchscheint.
    QPainter p(this);
    Style::paintWindowPlate(p, rect());
}

void AppletFloatingWindow::scheduleGeometryReport()
{
    // isVisible(): das Herstellen beim Start setzt die Geometrie, bevor
    // das Fenster steht. Ohne diese Bedingung meldete allein das
    // Herstellen eine Änderung zurück ins Profil — und schriebe damit
    // gerade das, was es eben gelesen hat.
    if (m_settleTimer && isVisible()) {
        m_settleTimer->start();
    }
}

} // namespace Longpath
