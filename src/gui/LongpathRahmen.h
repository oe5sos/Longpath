#pragma once
// no-port-check: Longpath-original.
// =================================================================
// src/gui/LongpathRahmen.h  (Longpath)
// =================================================================
// Jeder Longpath-Dialog im selben Rahmen wie die schwebenden Panels:
// Longpath-Titelleiste (Titel, Schloss, Vollbild, ✕), Glasplatte,
// Anfasser an den Kanten -- statt der Systemtitelleiste.
//
// Betreiber, 2026-12-13, am Audio-Chain-Fenster: „ich sehe, dass dieses
// fenster eckig ist ... wichtig, alle fenster sollten das gleiche design
// haben", und auf die Rueckfrage (die Apple-Punkte und damit das
// Ablegen ins Dock fallen weg): „Longpath-Rahmen".
//
// ── Warum ein Filter und keine vierzig Aenderungen ───────────────────
// Dieselbe Ueberlegung wie bei FensterKnoepfe: rund vierzig Klassen;
// in jede eine Zeile heisst, dass die einundvierzigste sie vergisst.
// Der Filter greift bei QEvent::Polish, also bevor das Fenster beim
// System angelegt wird.
//
// ── Was er anfasst ────────────────────────────────────────────────────
// Nur QDialog-Fenster aus Longpath (Klassenname „Longpath::…"), modal
// oder nicht. NICHT: Qt-eigene Dialoge (Dateiauswahl, QMessageBox,
// Farbwahl -- die bleiben, wie das System sie zeichnet), Popups,
// Werkzeugfenster, Sheets, schon rahmenlose Fenster, und jedes Fenster
// mit der Eigenschaft „longpathEigenerRahmen" = true.
//
// Schliessen ueber ✕ ist close(): bei einem modalen Dialog also reject(),
// wie der rote Punkt vorher.
//
// Modification history (Longpath):
//   2026-12-13 — Original fuer Longpath von Martin Fischer (OE5SOS),
//                KI-gestuetzt ueber Anthropic Claude (Claude Code).
// =================================================================

#include <QObject>

class QWidget;

namespace Longpath {

class LongpathRahmen : public QObject {
    Q_OBJECT
public:
    explicit LongpathRahmen(QObject* parent = nullptr) : QObject(parent) {}

    // Pruefstand und Aufrufer: bekommt `w` den Rahmen? Setzt ihn, wenn ja.
    static bool rahmenSetzen(QWidget* w);
    static bool hatRahmen(const QWidget* w);

protected:
    bool eventFilter(QObject* o, QEvent* e) override;
};

} // namespace Longpath
