#pragma once

// =================================================================
// src/gui/applets/AsrApplet.h  (Longpath)
// =================================================================
//
// Longpath-original.
//
// ── Was hier steht und was nicht ────────────────────────────────────
//
// Der mitgeschriebene Text der laufenden Verbindung. Ein Feld, ein
// Schalter, ein Zustandspunkt — mehr nicht.
//
// Bewusst KEINE Vertrauensfaerbung je Wort, wie sie AetherSDR hat: die
// setzt voraus, dass man den Zahlen des Erkenners glaubt. Bei einem
// oertlichen Whisper-Dienst haengen sie an Modell und Einstellung, und
// eine Farbe, die Zuverlaessigkeit behauptet, ohne sie zu haben, ist
// schlechter als keine. Die Zuversicht steht als Zahl an der Zeile;
// wer sie deuten will, kann es.
//
// Bewusst KEINE Sprechertrennung: die braucht Einbettungsmodelle ueber
// onnxruntime, und die haben wir nicht. Siehe AsrService.
//
// =================================================================
// Modification history (Longpath):
//   2026-08-23 — Angelegt fuer Longpath von Martin Fischer,
//                KI-gestuetzt ueber Anthropic Claude (Cowork).
//   2026-11-11 — Sprache hinter dem ⚙ (Deutsch/Englisch/Automatisch).
//                Martin Fischer, KI-gestuetzt ueber Anthropic Claude.
//   2026-12-02 — Rufzeichenzeile: die aus der Mitschrift gelesenen
//                Rufzeichen (asr/RufzeichenLeser, nach SparkGap), zum
//                Anklicken; der CQ-Rufer geht als Meldung hinaus.
//                Martin Fischer, KI-gestuetzt ueber Anthropic Claude.
// =================================================================

#include "asr/RufzeichenLeser.h"
#include "gui/applets/AppletWidget.h"

#include <QElapsedTimer>
#include <QPointer>
#include <QSet>
#include <QVector>

class QPushButton;
class QLabel;
class QMenu;
class QPlainTextEdit;

namespace Longpath {

class AsrService;

class AsrApplet : public AppletWidget {
    Q_OBJECT

public:
    explicit AsrApplet(RadioModel* model, QWidget* parent = nullptr);

    QString appletId()    const override { return QStringLiteral("Asr"); }
    QString appletTitle() const override { return tr("TRANSCRIPT"); }
    void    syncFromModel() override {}

    /// Der Dienst, dessen Text hier landet. Nicht im Besitz.
    void setService(AsrService* svc);

    /// Fuer Pruefungen: was gerade im Feld steht.
    QString text() const;

    /// Fuer die App (2026-12-14): der Mitschreiben-Knopf von aussen
    /// gedrueckt -- setChecked, also derselbe Weg wie ein Klick am Mac
    /// (toggled -> enableRequested -> MainWindow::setAsrEnabled).
    void setSchalterVonAussen(bool an);
    bool schalterAn() const;
    QString statusText() const;

    // ── Sprache hinter dem ⚙ (2026-11-11) ───────────────────────────
    //
    // Betreiber: die Mitschrift soll im Contest "die calls gleich als
    // kontrolle" liefern. Gemessen: mit der Vorgabe "de" hoert Whisper
    // englischen Contestbetrieb als Deutsch ("Roger" -> "Raja",
    // "November Tango" -> "Norway Tango") und findet nur halb so viele
    // Rufzeichen wie mit "en". Die Sprache war bisher nur unter
    // Setup > Transcription zu aendern; jetzt mit einem Griff im
    // Panelkopf (Martins Regel: Optionen rechts oben hinter dem ⚙).
    bool hasExtendedSettings() const override { return true; }
    void openExtendedSettings() override;
    /// Das Menue hinter dem ⚙. Oeffentlich fuer die Pruefung.
    QMenu* baueOptionsMenue(QWidget* parent);

    // ── Rufzeichen aus der Mitschrift (2026-12-02) ──────────────────
    //
    // Betreiber am 2026-11-11: die Mitschrift soll im Contest "die
    // calls gleich als kontrolle" liefern. Jeder Durchgang geht darum
    // durch den Rufzeichenleser; was er liest, steht in einer Zeile
    // ueber dem Text, das juengste vorn:
    //
    //     CQ WF8Z ✓ ×2 · K3NM · DL1ABC ✓
    //
    // "CQ" heisst: als CQ-Rufer gelesen (mit der Zahl der Lesungen),
    // "✓": steht in der MASTER.SCP. Ein Klick gibt das Rufzeichen ans
    // Logbuch — als Vorschlag, den der Betreiber prueft. Es ist eine
    // Kontrolle neben dem Callfeld, keine Eingabe (Messung 2026-11-11:
    // rund die Haelfte der Anrufer wird richtig gelesen).
    //
    // Die Regeln kennen nur EINE Frequenz. Verstellt der Betreiber sie
    // um mehr als 0,5 kHz, beginnt alles von vorn.

    /// Ein Durchgang, wie ihn der Dienst liefert — oeffentlich, damit die
    /// Pruefung ohne Dienst und ohne Uhr fahren kann.
    void verarbeite(const QString& text, float confidence, double khz, double tSek);

    /// Die bekannten Rufzeichen (MASTER.SCP). Der Konstruktor liest die
    /// Datei neben den Einstellungen selbst; das hier ist fuer Pruefungen.
    void setBekannteRufzeichen(const QSet<QString>& calls);

    /// Die Rufzeichenzeile als reiner Text. Fuer Pruefungen.
    QString rufzeichenZeile() const;

    /// Wo die MASTER.SCP gesucht wird: `AsrScpPath`, sonst MASTER.SCP
    /// im Datenordner neben dem Logbuch.
    static QString scpPfad();

signals:
    /// Was das Feld gerade zeigt, fuer die App (2026-12-14): eine Zeile
    /// der Mitschrift samt Uhrzeit und Sicherheit, wie appendLine sie
    /// schreibt (mit Zeilenende), und die Statuszeile darueber.
    void textGezeigt(const QString& zeile);
    void statusGezeigt(const QString& status);
    /// Der Mitschreiben-Knopf hat seinen Zustand gewechselt.
    void schalterGezeigt(bool an);
    /// Der Betreiber will die Erkennung an- oder abschalten. Das
    /// Applet schaltet NICHT selbst — MainWindow kennt den Abgriff und
    /// die Scheibe, dieses Feld kennt nur Buchstaben.
    void enableRequested(bool on);
    /// Die Sprache wurde im ⚙-Menue gewechselt und ist gespeichert
    /// (AsrLanguage). MainWindow uebernimmt sie in den laufenden Dienst.
    void languageChanged(const QString& code);
    /// Der Betreiber hat ein gelesenes Rufzeichen angeklickt.
    void callsignPicked(const QString& call);
    /// Ein CQ-Rufer wurde oft genug sauber gelesen (zwei Lesungen, drei
    /// fuer ein Rufzeichen ausserhalb der MASTER.SCP). Je Rufzeichen
    /// einmal, solange er auf der Frequenz bleibt.
    void runnerSpotted(const QString& call, double khz);

private:
    QString sprachZusatz() const;
    double  hoerFrequenzKhz() const;
    void    zeichneRufzeichenZeile();
    static bool schalter(const char* schluessel);
    void appendLine(const QString& text, float confidence);
    void setStatus(const QString& s, const QString& colour);

    QPointer<AsrService> m_service;
    QPlainTextEdit* m_text{nullptr};
    QPushButton*    m_enable{nullptr};
    QLabel*         m_status{nullptr};
    QLabel*         m_calls{nullptr};

    RufzeichenLeser::Mitschrift m_regel;
    QVector<RufzeichenLeser::Mitschrift::Gehoert> m_zuletzt;   ///< juengstes vorn
    QElapsedTimer   m_uhr;
    double          m_letzteKhz{0.0};
    int             m_bekannteAnzahl{0};
};

} // namespace Longpath
