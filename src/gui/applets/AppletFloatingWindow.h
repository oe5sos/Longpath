#pragma once

// =================================================================
// src/gui/applets/AppletFloatingWindow.h  (Longpath)
// =================================================================
//
// Longpath-original.
//
// ── Ein Applet als eigenes Fenster ───────────────────────────────────
//
// OE5SOS, 2026-08-16:
//
//   „Alle Widgets einzeln verschiebbar und frei am Bildschirm
//    positionierbar, auch auf einem zweiten Monitor."
//
// Das Gegenstück zu FloatingContainer, eine Ebene tiefer: der dort
// verwaltete ContainerWidget ist eine ganze Messfläche, hier geht es um
// EIN Applet aus der Spalte.
//
// ── Warum keine Wiederverwendung von FloatingContainer ───────────────
//
// Die Klasse ist an ContainerWidget gewachsen: takeOwner() nimmt einen
// ContainerWidget*, die Einklapp-Kopplung hängt an dessen
// minimisedChanged, und der Fenstertitel lautet „Longpath Meter
// [12345]". Ein Applet ist kein Meter. Was WIEDERVERWENDET wird, ist
// der Teil, der es verdient: ensureOnVisibleScreen() aus
// gui/WindowPlacement.h — derselbe Rumpf, der den Fall „der Monitor ist
// beim Start nicht mehr da" schon gelöst hat.
//
// ── Eigentum ─────────────────────────────────────────────────────────
//
// Das Fenster BESITZT das Applet, solange es abgelöst ist (Qt-Eltern-
// schaft über das Layout). Beim Andocken gibt releaseApplet() es
// unbeschädigt heraus; erst danach darf das Fenster sterben. Wer das
// Fenster löscht, ohne vorher releaseApplet() zu rufen, nimmt das
// Applet mit — und MainWindow hält rohe Zeiger darauf.
//
// ── Geometrie ────────────────────────────────────────────────────────
//
// Das Fenster BESITZT sie nicht, es MELDET sie. Besitzer ist das
// Profil (Entscheidung des Betreibers, 2026-08-16). geometrySettled()
// kommt am Ende einer Geste, nicht je Bildpunkt — dasselbe Muster wie
// StripEqPanel und ContainerWidget::endDrag().
//
// =================================================================
// Modification history (Longpath):
//   2026-08-16 — Created in C++20/Qt6 for NereusSDR by Martin Fischer,
//                 AI-assisted via Anthropic Claude (Cowork).
// =================================================================

#include <QElapsedTimer>
#include <QPointer>
#include <QString>
#include <QWidget>

class QTimer;

namespace Longpath {

class WindowTitleBar;
} // namespace Longpath
class QScrollArea;
namespace Longpath {

class AppletWidget;

class AppletFloatingWindow : public QWidget {
    Q_OBJECT

public:
    /// `applet` wird in das Fenster gehängt. `dockIndex` ist die Stelle
    /// im Stapel, an die es beim Andocken zurückkehrt — ohne sie landet
    /// jedes zurückgedockte Applet unten, und der Betreiber sortiert
    /// nach jedem Ausflug neu.
    /// `panelId` ist der Schluessel, unter dem dieses Fenster gefuehrt
    /// wird — die Panelkennung, nicht AppletWidget::appletId(). Er wird
    /// hereingereicht statt abgeleitet: das Fenster soll sich unter
    /// demselben Namen melden, unter dem es abgelegt wurde. Frueher las
    /// appletId() die Eigenkennung des Applets, und dockRequested kam
    /// damit unter einem Namen an, den m_floatingApplets nicht kannte.
    AppletFloatingWindow(AppletWidget* applet, const QString& panelId,
                         int dockIndex, QWidget* parent = nullptr);
    ~AppletFloatingWindow() override;

    AppletWidget* applet() const { return m_applet.data(); }
    /// Der Schluessel, unter dem dieses Fenster gefuehrt wird.
    QString appletId() const { return m_panelId; }

    int  dockIndex() const { return m_dockIndex; }
    void setDockIndex(int idx) { m_dockIndex = idx; }

    /// Das Applet unbeschädigt herausgeben — Elternteil nullptr, nicht
    /// gelöscht. Danach hält dieses Fenster es nicht mehr, und der
    /// Aufrufer ist dran, es wieder einzuhängen.
    AppletWidget* releaseApplet();

    /// Setzt eine vernuenftige Anfangsgroesse — NACHDEM das Applet
    /// sichtbar ist.
    ///
    /// Im Baukasten ginge es nicht: solange das Applet versteckt ist,
    /// verlangt die Anordnung fast nichts; sobald es auftaucht,
    /// meldet sie ihre echte Mindestgroesse und zieht das Fenster mit
    /// auf. Der Betreiber hat am 2026-08-20 genau das gesehen — „wenn
    /// ich dies klicke wird es nur komplett gross, fuer den ganzen
    /// bildschirm". Dieselbe Falle wie bei
    /// PanFloatingWindow::applyDefaultSize, dort seit demselben Tag
    /// beschrieben.
    void applyDefaultSize();

    /// Das Rechteck, das beim ERSTEN Zeigen gelten soll (2026-12-01).
    ///
    /// Betreiber an der Flex: das RTTY-Fenster ging als ~160x80 auf,
    /// obwohl Profil und gemerkte Groesse 525x221 sagten. Es war beim Start
    /// aus dem Profil angelegt worden, aber verborgen (ohne DIGL ist RTTY
    /// nicht verfuegbar), und wurde erst Minuten spaeter vom RTTY-Klick
    /// gezeigt. Unter Cocoa meldet ein natives Fenster beim ersten show()
    /// spontan eine Groesse um 164x30, Qt uebernimmt sie, die Untergrenze
    /// macht daraus eine Briefmarke (Befund vom 2026-11-12, damals nur fuer
    /// das sofortige Zeigen in detachApplet() behoben). Dieses Rechteck
    /// setzt showEvent() erneut -- gleich und nach einem Umlauf.
    void setzeSollRechteck(const QRect& r) { m_letzteGute = r; }

signals:
    /// Der Bediener will es zurück in die Spalte (Fenster geschlossen).
    void dockRequested(const QString& appletId);

    /// Lage oder Grösse stehen still. Am ENDE der Geste, nicht je
    /// Bildpunkt: wer darauf hin ins Profil schreibt, soll einmal
    /// schreiben und nicht vierzigmal.
    void geometrySettled(const QString& appletId);
    /// Das Fenster wurde an dieser Stelle losgelassen. MainWindow
    /// entscheidet, ob dort ein Kombi-Feld liegt.
    void abgelegtBei(const QPoint& globalPos);

protected:
    void closeEvent(QCloseEvent* ev) override;
    void showEvent(QShowEvent* ev) override;
    void moveEvent(QMoveEvent* ev) override;
    void resizeEvent(QResizeEvent* ev) override;
    /// Die Platte (Glas & Tiefe): Verlauf und Rahmen, selbst gemalt —
    /// ein Stylesheet-Grund greift an einem rahmenlosen Top-Level-Fenster
    /// nicht zuverlaessig (auf dem Werkzeug-Blatt blieb es hell).
    void paintEvent(QPaintEvent* ev) override;

private:
    void scheduleGeometryReport();

    QPointer<AppletWidget> m_applet;
    QString m_panelId;
    int      m_dockIndex{-1};
    QTimer*  m_settleTimer{nullptr};
    WindowTitleBar* m_titleBar{nullptr};
    bool m_sizedOnce{false};
    // Die letzte Geometrie, die keine Briefmarke war: aus dem Profil
    // (setzeSollRechteck) und danach aus jedem sichtbaren resizeEvent.
    QRect m_letzteGute;
    bool istBriefmarke(const QSize& s) const;
    void stelleLetzteGuteHer();
    QScrollArea* m_scroll{nullptr};

    /// Gleiche Grössenordnung wie StripEqPanel. Lang genug, dass ein
    /// Zug über den halben Schirm eine Meldung erzeugt und nicht
    /// hundert; kurz genug, dass ein Absturz kurz nach dem Loslassen
    /// nichts kostet.
    static constexpr int kSettleMs = 400;

    /// Laeuft seit dem Konstruktor. Siehe kDockGuardMs: der ↙-Knopf
    /// dieses Fensters landet beim Entstehen fast exakt dort, wo eben
    /// noch der ↗-Knopf in der Spalte sass.
    QElapsedTimer m_createdAt;

    /// Sperrfrist fuer m_titleBar::dockRequested nach dem Entstehen.
    /// Siehe die Begruendung am Verbindungsort in der .cpp. Kurz genug,
    /// dass ein wirklich gewollter Klick auf ↙ eine halbe Sekunde
    /// spaeter immer noch andockt.
    static constexpr int kDockGuardMs = 600;
};

} // namespace Longpath
