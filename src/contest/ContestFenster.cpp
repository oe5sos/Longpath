// =================================================================
// src/contest/ContestFenster.cpp  (Longpath)
// =================================================================
//
// Longpath-original (2026-11-04). Siehe ContestFenster.h. Diese Datei
// gehoert zur Bibliothek LongpathContestBruecke und sieht die
// Kopfdateien des Contestprogramms -- und NUR die; nichts aus
// Longpaths src/.
// =================================================================
#include "ContestFenster.h"

#include "app/AppController.h"
#include "app/Datenverzeichnis.h"
#include "app/SingleInstanceGuard.h"
#include "data/LogBackup.h"
#include "ui/MainWindow.h"
#include "ui/PanelContainerWidget.h"
#include "ui/StyleKit.h"
#include "ui/UnifiedLogWidget.h"
#include "../gui/WindowPlacementBruecke.h"

#include <QApplication>
#include <QDir>
#include <QEvent>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStatusBar>
#include <QScreen>
#include <QPointer>
#include <QTimer>

namespace Longpath {

namespace {
// ── Die Contest-Panels aufs Raster (2026-11-05) ─────────────────────
//
// Betreiber, mit Bild: "hier funktioniert der raster nicht mit der
// anordnung der fenster" -- Karte, Log und Chat standen schief zum
// Panadapter. Longpaths vier schwebende Fensterklassen rufen aus ihrem
// moveEvent/resizeEvent `snapToGridAfterSettle()` und `meldeZug()`
// (hier gebuendelt als rasterWieSchwebendesFenster());
// ein Panel des Contestprogramms zieht sich mit EIGENEM Mauscode
// (PanelContainerWidget::updateDrag -> move()) und wusste von beidem
// nichts. Derselbe Aufruf, nur von aussen: ein Ereignisfilter je Panel,
// wirksam, solange das Panel ein Fenster ist (abgeloest); in der
// Flaeche des Logbuchs rastert das Contestprogramm selbst.
//
// Schiebt das Raster (oder Longpath sonst: Profil, Mitziehen), meldet
// sich das ueber `eigeneBewegungLebt()`. Dann zusaetzlich
// trySetGeometry() mit der neuen Lage: das loest
// `geometryApplied` aus, und der PanelLayoutManager des
// Contestprogramms merkt sich die gerasterte Lage -- sonst stuende im
// gespeicherten Layout die Lage von VOR dem Einrasten.
class PanelRaster : public QObject {
public:
    explicit PanelRaster(Contestprogramm::PanelContainerWidget* panel)
        : QObject(panel), m_panel(panel)
    {
        panel->installEventFilter(this);
    }

protected:
    bool eventFilter(QObject* obj, QEvent* ev) override
    {
        if (obj == m_panel && m_panel->isWindow()
            && (ev->type() == QEvent::Move || ev->type() == QEvent::Resize)) {
            // IMMER melden, auch beim eigenen Schub: erst der Lauf danach
            // sieht "Rahmen == Ziel" und schliesst den Versuch ab -- sonst
            // gilt der naechste Zug auf dieselbe Rasterlinie als "das
            // System haelt das Fenster fest" und wird verworfen.
            Longpath::rasterWieSchwebendesFenster(m_panel);
            if (Longpath::eigeneBewegungLebt()) {
                m_panel->trySetGeometry(m_panel->geometry());
            }
        }
        return QObject::eventFilter(obj, ev);
    }

private:
    Contestprogramm::PanelContainerWidget* m_panel;
};
} // namespace

namespace {
// ── Das ✕ am eingebetteten Logbuch versteckt nur (2026-11-05) ────────
//
// Bis heute schloss es das Fenster (WA_DeleteOnClose): Controller und
// Datenbank gingen hinterher, und die schwebenden Panels -- seit #74
// Geschwister am Longpath-Hauptfenster, nicht mehr Kinder des Logbuchs
// -- ueberlebten das mit totem Controller. Ihre Anordnung war damit auch
// fort: niemand sicherte sie mehr. Eingebettet ist das Logbuch-Fenster
// nur eine Ansicht auf das laufende Contestprogramm; das ✕ nimmt die
// Ansicht weg, Tools > Contest Logbook holt sie wieder. Abgebaut wird
// nur noch ueber schliesse() -- beim Beenden von Longpath.
class LogbuchKreuz : public QObject {
public:
    LogbuchKreuz(QWidget* fenster, ContestFenster* bruecke)
        : QObject(fenster), m_fenster(fenster), m_bruecke(bruecke)
    {
        fenster->installEventFilter(this);
    }

protected:
    bool eventFilter(QObject* obj, QEvent* ev) override
    {
        if (obj == m_fenster) {
            if (ev->type() == QEvent::Close) {
                m_fenster->hide();
                ev->ignore();
                emit m_bruecke->anordnungGeaendert();
                return true;
            }
            if (ev->type() == QEvent::Show || ev->type() == QEvent::Hide) {
                emit m_bruecke->anordnungGeaendert();
            }
        }
        return QObject::eventFilter(obj, ev);
    }

private:
    QWidget*        m_fenster;
    ContestFenster* m_bruecke;
};
} // namespace

struct ContestFenster::Innen {
    std::unique_ptr<Contestprogramm::SingleInstanceGuard> wache;
    std::unique_ptr<Contestprogramm::AppController>       steuerung;
    QPointer<Contestprogramm::MainWindow>                 fenster;
    QPointer<QWidget>                                     startcheck;
    QPointer<LogbuchKreuz>                                kreuz;
};

ContestFenster::ContestFenster(QObject* parent)
    : QObject(parent)
    , m_innen(std::make_unique<Innen>())
{
}

ContestFenster::~ContestFenster()
{
    schliesse();
}

QString ContestFenster::datenverzeichnis()
{
    return Contestprogramm::standardDatenverzeichnis();
}

bool ContestFenster::oeffne(QString* grund, QWidget* elternFenster)
{
    const bool schonDa = m_innen->fenster != nullptr;
    if (!lade(grund, elternFenster)) { return false; }
    if (schonDa) {
        m_innen->fenster->setWindowState(
            (m_innen->fenster->windowState() & ~Qt::WindowMinimized) | Qt::WindowActive);
    }
    m_innen->fenster->show();
    m_innen->fenster->raise();
    m_innen->fenster->activateWindow();
    if (!schonDa) { emit geoeffnet(); }
    return true;
}

bool ContestFenster::lade(QString* grund, QWidget* elternFenster)
{
    if (m_innen->fenster) { return true; }

    const QString ordner = datenverzeichnis();
    if (!QDir().mkpath(ordner)) {
        if (grund) {
            *grund = QStringLiteral("Cannot create the data directory: %1").arg(ordner);
        }
        return false;
    }

    // Dieselbe Wache wie eigenstaendig, auf demselben Verzeichnis: laeuft
    // das Contestprogramm schon als eigenes Programm, darf hier kein
    // zweiter Schreiber an dasselbe Log. tryAcquire() holt in dem Fall
    // das fremde Fenster nach vorn.
    auto wache = std::make_unique<Contestprogramm::SingleInstanceGuard>(ordner);
    if (!wache->tryAcquire()) {
        if (grund) {
            *grund = QStringLiteral(
                "The Contestprogramm is already running as its own program; "
                "its window has been brought to the front. Quit it there "
                "first, then open the logbook here.");
        }
        return false;
    }

    auto steuerung = std::make_unique<Contestprogramm::AppController>();
    // CAT kommt hier von Longpath selbst; ein zweiter rigctld wuerde ihm
    // den Anschluss wegnehmen.
    steuerung->setRigctldSelbstStarten(false);
    QString fehler;
    if (!steuerung->openDatabase(Contestprogramm::datenbankPfad(ordner), &fehler)) {
        if (grund) {
            *grund = QStringLiteral("The logbook database could not be opened:\n%1\n%2")
                         .arg(Contestprogramm::datenbankPfad(ordner), fehler);
        }
        wache->release();
        return false;
    }

    // Das Farbthema des Contestprogramms gilt fuer SEINE Widgets; das
    // Stylesheet kommt an das Fenster, nicht an die Anwendung -- Longpath
    // hat sein eigenes.
    Contestprogramm::Style::setActiveTheme(steuerung->settings().colorTheme);
    // Panels als eigene Fenster ohne Systemrahmen, eckig, mit ↙ zurueck
    // -- wie Longpaths eigene Fenster (Betreiber 2026-11-04: "alle panels
    // haben hier noch runde kanten, dies bitte auf eckig umstellen").
    // Eigenstaendig behaelt das Contestprogramm den Systemrahmen.
    Contestprogramm::PanelContainerWidget::setzeRahmenlosSchwebend(elternFenster != nullptr);
    auto* fenster = new Contestprogramm::MainWindow(*steuerung, elternFenster);
    fenster->setAttribute(Qt::WA_DeleteOnClose);
    fenster->setStyleSheet(Contestprogramm::Style::appStyleSheet());
    if (elternFenster) {
        // Dieselbe Ebene wie Longpaths schwebende Panels (PanFloatingWindow,
        // AppletFloatingWindow: Qt::Tool mit dem Hauptfenster als Eltern).
        // Nur so steht das Logbuch nach einem Klick ueber ihnen -- ein
        // gewoehnliches Fenster liegt auf macOS IMMER unter einem NSPanel
        // der schwebenden Ebene, egal wer zuletzt geklickt wurde.
        // Die Knoepfe des Rahmens bleiben: nur der Fenstertyp wechselt.
        fenster->setWindowFlags((fenster->windowFlags() & ~Qt::WindowType_Mask)
                                | Qt::Tool);
        // Ein Werkzeugfenster verschwindet auf macOS, sobald das Programm
        // nicht mehr vorn ist. Fuer ein Logbuch waere das falsch: es soll
        // stehen bleiben, auch wenn der Betreiber kurz im Browser ist.
        fenster->setAttribute(Qt::WA_MacAlwaysShowToolWindow);
    }

    m_innen->wache     = std::move(wache);
    m_innen->steuerung = std::move(steuerung);
    m_innen->fenster   = fenster;

    // ── Der Stick (2026-11-08) ────────────────────────────────────────
    //
    // Am 07.11. stand den ganzen Nachmittag „Zweiter Sicherungsordner nicht
    // erreichbar" im Protokoll, und niemand sah es: eigenstaendig zeigt das
    // Logbuch das in seiner Statuszeile, und die gibt es in Longpath nicht.
    // Gemeldet wird beim Oeffnen, nicht erst beim ersten QSO, damit es vor
    // dem Contest auffaellt. Dieselbe Pruefung wie im Startcheck.
    // Spaetere Fehlschlaege kommen ueber die Statuszeile (unten), hier nur
    // der Stand beim Oeffnen.
    if (Contestprogramm::LogBackup* sicherung = m_innen->steuerung->logBackup()) {
        const QString zweit = sicherung->mirrorDirectory();
        const bool erreichbar = zweit.isEmpty()
            || QFileInfo(zweit).isWritable()
            || (!QFileInfo::exists(zweit) && QFileInfo(QFileInfo(zweit).path()).isWritable());
        if (!erreichbar) {
            QTimer::singleShot(0, this, [this, zweit]() {
                emit sicherungsWarnung(
                    QStringLiteral("Zweiter Sicherungsordner nicht erreichbar: %1 — Stick eingesteckt?")
                        .arg(zweit));
            });
        }
    }
    // ── Die Statuszeile des Logbuchs (2026-11-08) ─────────────────────
    //
    // Eingebettet ist sie nicht zu sehen, und darin steht, was der Betreiber
    // wissen muss: „Exchange unvollstaendig -- Enter nochmals loggt
    // trotzdem", „dieses Band hat der Contest nicht", „Journal konnte nicht
    // geschrieben werden", geloeschte QSOs mit Strg+Z, Sked-Vorschlaege.
    // Gefunden, weil die Stick-Warnung am 07.11. genauso verschwand.
    if (elternFenster) {
        connect(fenster->statusBar(), &QStatusBar::messageChanged, this,
                [this](const QString& text) {
            bool warnung = false;
            if (meldungGehoertNachAussen(text, &warnung)) {
                emit logbuchMeldung(text, warnung);
            }
        });
    }

    if (elternFenster) {
        m_innen->kreuz = new LogbuchKreuz(fenster, this);
        for (const PanelEintrag& e : panels()) {
            auto* panel = qobject_cast<Contestprogramm::PanelContainerWidget*>(
                fenster->panelFenster(e.id));
            if (panel && !panel->property("longpathRaster").toBool()) {
                new PanelRaster(panel);
                panel->setProperty("longpathRaster", true);
                // Jede Aenderung der Anordnung meldet sich -- der Wirt
                // schreibt sie ins Profil (gedaempft).
                connect(panel, &Contestprogramm::PanelContainerWidget::floatingChanged,
                        this, [this](bool) { emit anordnungGeaendert(); });
                connect(panel, &Contestprogramm::PanelContainerWidget::versteckt,
                        this, [this](const QString&) { emit anordnungGeaendert(); });
                connect(panel, &Contestprogramm::PanelContainerWidget::geometryEdited,
                        this, &ContestFenster::anordnungGeaendert);
                connect(panel, &Contestprogramm::PanelContainerWidget::geometryApplied,
                        this, [this](const QRect&) { emit anordnungGeaendert(); });
            }
        }
    }

    // Geht das Fenster zu (Schliessknopf, closeEvent sichert das Layout),
    // kommen Controller und Wache hinterher -- aber erst, wenn das Fenster
    // wirklich fort ist; es greift bis zuletzt in den Controller.
    connect(fenster, &QObject::destroyed, this, [this]() {
        m_innen->fenster = nullptr;
        QTimer::singleShot(0, this, [this]() {
            // Ist inzwischen ein neues Logbuch offen, gehoeren Controller
            // und Datenbank IHM. Dieser Auftrag raeumte sie ihm weg, und
            // das Fenster griff danach ins Leere (Absturz in
            // ContestDatabase::setSettingValue, gefunden 2026-11-06).
            if (m_innen->fenster) { return; }
            m_innen->steuerung.reset();
            if (m_innen->wache) { m_innen->wache->release(); }
            m_innen->wache.reset();
            emit geschlossen();
        });
    });
    // "Neu starten" aus dem Contestprogramm (Farbthema, Wiederherstellung):
    // eigenstaendig startet das den Prozess neu; hier geht das Fenster zu
    // und wieder auf.
    connect(fenster, &Contestprogramm::MainWindow::restartRequested, this, [this]() {
        schliesse();
        QTimer::singleShot(0, this, [this]() { oeffne(nullptr); });
    });
    connect(m_innen->wache.get(), &Contestprogramm::SingleInstanceGuard::activateRequested,
            this, [this]() { oeffne(nullptr); });
    return true;
}

// ── Die Panels einzeln ──────────────────────────────────────────────

QList<ContestFenster::PanelEintrag> ContestFenster::panels()
{
    static const QHash<QString, QStringList> schlagworte = {
        {QStringLiteral("unifiedlog"),   {QStringLiteral("log"), QStringLiteral("qso"), QStringLiteral("callsign"), QStringLiteral("rufzeichen")}},
        {QStringLiteral("rotorrow"),     {QStringLiteral("rotor"), QStringLiteral("antenne"), QStringLiteral("richtung"), QStringLiteral("azimut")}},
        {QStringLiteral("map"),          {QStringLiteral("karte"), QStringLiteral("map"), QStringLiteral("verbindungen"), QStringLiteral("qsos")}},
        {QStringLiteral("suggestion"),   {QStringLiteral("ziel"), QStringLiteral("naechstes"), QStringLiteral("vorschlag")}},
        {QStringLiteral("ratemeter"),    {QStringLiteral("rate"), QStringLiteral("tempo"), QStringLiteral("qso/h")}},
        {QStringLiteral("checkpartial"), {QStringLiteral("check"), QStringLiteral("partial"), QStringLiteral("dupe")}},
        {QStringLiteral("bandmap"),      {QStringLiteral("bandmap"), QStringLiteral("spots"), QStringLiteral("cluster")}},
        {QStringLiteral("skeds"),        {QStringLiteral("skeds"), QStringLiteral("termine"), QStringLiteral("verabredung")}},
        {QStringLiteral("chat"),         {QStringLiteral("chat"), QStringLiteral("on4kst"), QStringLiteral("kst")}},
        {QStringLiteral("wasserfall"),   {QStringLiteral("wasserfall"), QStringLiteral("waterfall"), QStringLiteral("spektrum")}},
    };
    QList<PanelEintrag> liste;
    for (const Contestprogramm::MainWindow::PanelEintrag& e
         : Contestprogramm::MainWindow::panelEintraege()) {
        liste.append({e.id, e.titel, schlagworte.value(e.id, {e.id})});
    }
    return liste;
}

bool ContestFenster::istPanelSchwebend(const QString& id) const
{
    return m_innen->fenster && m_innen->fenster->istPanelSchwebend(id);
}

bool ContestFenster::zeigePanelAlsFenster(const QString& id, QString* grund,
                                          QWidget* elternFenster, bool aktivieren)
{
    if (!lade(grund, elternFenster)) { return false; }
    Contestprogramm::MainWindow* log = m_innen->fenster;
    QWidget* panel = log->panelFenster(id);
    if (!panel) {
        if (grund) { *grund = QStringLiteral("Unknown logbook panel: %1").arg(id); }
        return false;
    }
    const bool warSchonFenster = log->istPanelSchwebend(id);
    log->setzePanelSchwebend(id, true);
    if (!warSchonFenster && !log->isVisible() && elternFenster) {
        // Aus einem nie gezeigten Logbuch kommt das Panel ohne Platz:
        // neben das Elternfenster, gestaffelt nach der Zahl der schon
        // schwebenden Panels, damit zwei nicht uebereinander liegen.
        int schwebend = 0;
        for (const PanelEintrag& e : panels()) {
            if (e.id != id && log->istPanelSchwebend(e.id)) { ++schwebend; }
        }
        const QPoint ecke = elternFenster->frameGeometry().topLeft()
                            + QPoint(96 + 40 * schwebend, 120 + 40 * schwebend);
        panel->move(ecke);
    }
    panel->raise();
    if (aktivieren) { panel->activateWindow(); }
    return true;
}

int ContestFenster::sperreAllePanels(bool an)
{
    if (!m_innen->fenster) { return 0; }
    int n = 0;
    for (const PanelEintrag& e : panels()) {
        auto* panel = qobject_cast<Contestprogramm::PanelContainerWidget*>(
            m_innen->fenster->panelFenster(e.id));
        if (panel && panel->isLocked() != an) {
            panel->setLocked(an);
            ++n;
        }
    }
    return n;
}

void ContestFenster::dockePanel(const QString& id)
{
    if (m_innen->fenster) { m_innen->fenster->setzePanelSchwebend(id, false); }
}

QWidget* ContestFenster::panelFenster(const QString& id) const
{
    return m_innen->fenster ? m_innen->fenster->panelFenster(id) : nullptr;
}

// ── Die Anordnung fuer das Profil ───────────────────────────────────

QVariantMap ContestFenster::anordnungDerPanels() const
{
    QVariantMap aus;
    if (!m_innen->fenster) { return aus; }
    for (const PanelEintrag& e : panels()) {
        if (!m_innen->fenster->istPanelSchwebend(e.id)) { continue; }
        QWidget* panel = m_innen->fenster->panelFenster(e.id);
        if (!panel || !panel->isWindow() || panelInFremdemGehaeuse(e.id)) { continue; }
        const QRect r = panel->frameGeometry();
        aus.insert(e.id, QVariantMap{{QStringLiteral("x"), r.x()},
                                     {QStringLiteral("y"), r.y()},
                                     {QStringLiteral("w"), r.width()},
                                     {QStringLiteral("h"), r.height()}});
    }
    return aus;
}

bool ContestFenster::logbuchSichtbar() const
{
    return m_innen->fenster && m_innen->fenster->isVisible();
}

bool ContestFenster::stelleAnordnungHer(const QVariantMap& panelsSoll, bool logbuch,
                                        QString* grund, QWidget* elternFenster)
{
    if (!lade(grund, elternFenster)) { return false; }
    Contestprogramm::MainWindow* log = m_innen->fenster;
    for (const PanelEintrag& e : panels()) {
        // Im Combined-Feld: das Feld fuehrt es (kombiInhalt im Profil).
        if (panelInFremdemGehaeuse(e.id)) { continue; }
        const bool soll = panelsSoll.contains(e.id);
        if (!soll) {
            if (log->istPanelSchwebend(e.id)) { log->setzePanelSchwebend(e.id, false); }
            continue;
        }
        if (!zeigePanelAlsFenster(e.id, grund, elternFenster, /*aktivieren=*/false)) { return false; }
        const QVariantMap r = panelsSoll.value(e.id).toMap();
        QRect rahmen(r.value(QStringLiteral("x")).toInt(),
                     r.value(QStringLiteral("y")).toInt(),
                     r.value(QStringLiteral("w")).toInt(),
                     r.value(QStringLiteral("h")).toInt());
        QWidget* panel = log->panelFenster(e.id);
        // Innerhalb des Schirms (2026-11-05, live: der Chat ragte rechts
        // hinaus, und das Raster konnte ihn dort nicht einfangen). Die
        // Groesse bleibt, die Lage rueckt hinein.
        if (panel && panel->screen()) {
            const QRect frei = panel->screen()->availableGeometry();
            if (rahmen.right() > frei.right())   { rahmen.moveRight(frei.right()); }
            if (rahmen.bottom() > frei.bottom()) { rahmen.moveBottom(frei.bottom()); }
            if (rahmen.left() < frei.left())     { rahmen.moveLeft(frei.left()); }
            if (rahmen.top() < frei.top())       { rahmen.moveTop(frei.top()); }
        }
        if (panel && rahmen.isValid() && rahmen.width() >= 16 && rahmen.height() >= 16) {
            // Eigene Bewegung: kein Zug des Bedieners, kein Schutzrahmen.
            // Rahmenlos: Rahmen == Geometrie.
            const Longpath::EigeneBewegungBruecke eigen;
            panel->setGeometry(rahmen);
        }
    }
    if (logbuch) {
        if (!oeffne(grund, elternFenster)) { return false; }
    } else if (log->isVisible()) {
        log->hide();
    }
    return true;
}

// ── Ein Panel in einem fremden Gehaeuse ─────────────────────────────

QWidget* ContestFenster::panelFuerFremdesGehaeuse(const QString& id, QString* grund,
                                                  QWidget* elternFenster)
{
    if (!lade(grund, elternFenster)) { return nullptr; }
    Contestprogramm::MainWindow* log = m_innen->fenster;
    auto* panel = qobject_cast<Contestprogramm::PanelContainerWidget*>(log->panelFenster(id));
    if (!panel) {
        if (grund) { *grund = QStringLiteral("Unknown logbook panel: %1").arg(id); }
        return nullptr;
    }
    if (panel->fremdesGehaeuse()) { return panel; }
    if (!log->istPanelSichtbar(id)) { log->setzePanelSichtbar(id, true); }
    if (!log->istPanelSchwebend(id)) { log->setzePanelSchwebend(id, true); }
    panel->setzeFremdesGehaeuse(true);
    panel->hide();
    emit anordnungGeaendert();
    return panel;
}

void ContestFenster::nimmPanelZurueck(const QString& id, const QRect& dort)
{
    if (!m_innen->fenster) { return; }
    Contestprogramm::MainWindow* log = m_innen->fenster;
    auto* panel = qobject_cast<Contestprogramm::PanelContainerWidget*>(log->panelFenster(id));
    if (!panel || !panel->fremdesGehaeuse()) { return; }
    panel->setzeFremdesGehaeuse(false);
    // Erst in die Flaeche -- dort hat es seinen Elternteil wieder --
    // und von da, wenn gewuenscht, als Werkzeugfenster am Hauptfenster
    // dorthin, wo es losgelassen wurde.
    log->setzePanelSchwebend(id, false);
    if (dort.isValid()) {
        log->setzePanelSchwebend(id, true);
        if (panel->isWindow()) {
            const Longpath::EigeneBewegungBruecke eigen;
            panel->setGeometry(dort);
        }
    }
    emit anordnungGeaendert();
}

bool ContestFenster::panelInFremdemGehaeuse(const QString& id) const
{
    if (!m_innen->fenster) { return false; }
    auto* panel = qobject_cast<Contestprogramm::PanelContainerWidget*>(
        m_innen->fenster->panelFenster(id));
    return panel && panel->fremdesGehaeuse();
}

QString ContestFenster::panelIdVon(const QWidget* w)
{
    auto* panel = qobject_cast<const Contestprogramm::PanelContainerWidget*>(w);
    return panel ? panel->id() : QString();
}

void ContestFenster::raeumeAnordnung()
{
    if (!m_innen->fenster) { return; }
    for (const PanelEintrag& e : panels()) {
        if (panelInFremdemGehaeuse(e.id)) { continue; }   // das Gehaeuse fuehrt es
        if (m_innen->fenster->istPanelSchwebend(e.id)) {
            m_innen->fenster->setzePanelSchwebend(e.id, false);
        }
    }
    if (m_innen->fenster->isVisible()) { m_innen->fenster->hide(); }
}

void ContestFenster::schliesse()
{
    if (m_innen->fenster) {
        Contestprogramm::MainWindow* f = m_innen->fenster;
        // Die schwebenden Panels haengen als Geschwister am Longpath-
        // Hauptfenster (2026-11-04), nicht mehr am Logbuch: vor dem
        // Loeschen zurueck in die Flaeche, sonst ueberlebten sie es mit
        // totem Controller.
        //
        // Dasselbe fuer ein Panel in einem fremden Gehaeuse (Combined): geht
        // das Gehaeuse zuerst, stirbt das Panel mit ihm, und ~MainWindow des
        // Logbuchs greift in einen toten Zeiger. So endeten seit dem
        // 2026-11-04 acht Beenden in einem Absturz, jedesmal VOR der letzten
        // Sicherung.
        for (const PanelEintrag& e : panels()) {
            if (panelInFremdemGehaeuse(e.id)) { nimmPanelZurueck(e.id, QRect()); }
            if (f->istPanelSchwebend(e.id)) { f->setzePanelSchwebend(e.id, false); }
        }
        m_innen->fenster = nullptr;
        // Das ✕-Filter wuerde dieses close() in ein hide() verwandeln.
        if (m_innen->kreuz) { f->removeEventFilter(m_innen->kreuz); delete m_innen->kreuz; }
        // Synchron abbauen, nicht deleteLater: der Controller geht gleich
        // hinterher, und das Fenster darf dann nicht mehr leben.
        f->setAttribute(Qt::WA_DeleteOnClose, false);
        f->close();
        delete f;
    }
    m_innen->steuerung.reset();
    if (m_innen->wache) { m_innen->wache->release(); }
    m_innen->wache.reset();
}

bool ContestFenster::meldungGehoertNachAussen(const QString& text, bool* warnung)
{
    const QString t = text.trimmed();
    if (t.isEmpty()) { return false; }
    // Was nur mitlaeuft: der Dauerstand „Ruf | Contest | n QSOs", das Echo
    // jeder Frequenz „144.300 MHz · 2m", Band und Betriebsart (zeigt
    // Longpath selbst), die Morsegeschwindigkeit und das Umraeumen der Panels.
    static const QRegularExpression rauschen(QStringLiteral(
        "^(.* \\| .* \\| \\d+ QSOs"
        "|[0-9.]+ MHz · .*"
        "|Band \\S+"
        "|Betriebsart \\S+"
        "|CW \\d+ WpM"
        "|ESM: .*"
        "|.* liegt (jetzt im Seitenbereich|wieder auf der Fläche))$"));
    if (rauschen.match(t).hasMatch()) { return false; }
    if (warnung) {
        static const QRegularExpression schlecht(QStringLiteral(
            "(fehlgeschlagen|nicht erreichbar|nicht verstanden|konnte nicht|"
            "unvollständig|außerhalb|hat der Contest nicht|nicht beschreibbar|"
            "kommt kein Ton|beendet \\(Code)"), QRegularExpression::CaseInsensitiveOption);
        *warnung = schlecht.match(t).hasMatch()
                   || t.startsWith(QStringLiteral("rigctld"))
                   || t.startsWith(QStringLiteral("rotctld"));
    }
    return true;
}

bool ContestFenster::zeigeStartcheck()
{
    if (!m_innen->fenster) { return false; }
    m_innen->startcheck = m_innen->fenster->zeigeStartcheck(m_innen->kreuz != nullptr);
    return m_innen->startcheck != nullptr;
}

QWidget* ContestFenster::startcheckForTest() const
{
    return m_innen->startcheck;
}

bool ContestFenster::istOffen() const
{
    return !m_innen->fenster.isNull();
}

QWidget* ContestFenster::fenster() const
{
    return m_innen->fenster;
}

namespace {

// Die Eingabezeile des Logbuchs. Meist ein Kind des Logbuch-Fensters; als
// Panel in Longpaths Combined-Feld (panelFuerFremdesGehaeuse) haengt sie
// aber woanders -- dann ueber alle Widgets der Anwendung.
Contestprogramm::UnifiedLogWidget* eingabezeile(QWidget* logbuch)
{
    if (!logbuch) { return nullptr; }
    if (auto* z = logbuch->findChild<Contestprogramm::UnifiedLogWidget*>()) { return z; }
    for (QWidget* w : QApplication::allWidgets()) {
        if (auto* z = qobject_cast<Contestprogramm::UnifiedLogWidget*>(w)) { return z; }
    }
    return nullptr;
}

} // namespace

bool ContestFenster::setzeRufzeichen(const QString& call)
{
    if (!istOffen() || call.trimmed().isEmpty()) { return false; }
    Contestprogramm::UnifiedLogWidget* z = eingabezeile(m_innen->fenster);
    if (!z) { return false; }
    z->setCallsign(call.trimmed().toUpper());
    return true;
}

QString ContestFenster::rufzeichen() const
{
    Contestprogramm::UnifiedLogWidget* z =
        istOffen() ? eingabezeile(m_innen->fenster) : nullptr;
    return z ? z->callsign() : QString();
}

} // namespace Longpath
