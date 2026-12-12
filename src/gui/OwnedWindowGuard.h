// SPDX-License-Identifier: GPL-3.0-or-later
// =================================================================
// src/gui/OwnedWindowGuard.h  (Longpath)
// =================================================================
// Longpath-original. No Thetis port.
//
// Ein Fenster darf nicht sterben, nur weil sein altes Besitzerfenster
// stirbt.
//
// Der Fall (2026-12-12, Windows-Testbau 3, Profilwechsel Standard ->
// LOGBUCH): 1,2 s nach dem Wechsel meldete Qt "External WM_DESTROY
// received" fuer das Logbuch-Fenster, und es liess sich nicht mehr
// oeffnen. Auf dem Mac gibt es das nicht.
//
// Die Mechanik, aus Qts eigenem Quelltext (6.8.3, qwindowswindow.cpp):
// Unter Windows ist ein "transient parent" ein BESITZER (GWL_HWNDPARENT).
// Zerstoert Windows das Besitzerfenster, zerstoert es die besessenen
// Fenster mit. Qt weiss das (QTBUG-35499) und loest beim Zerstoeren eines
// Fensters alle Fenster vom Besitzer, deren transientParent() es ist --
// aber es setzt den Windows-Besitzer nur beim Anzeigen
// (QWindowsWindow::updateTransientParent, show) und beim Erzeugen neu,
// NICHT in QWindow::setTransientParent. Haengt man ein Widget um, dessen
// Fenster schon offen ist (das Logbuch-Fenster haengt als Kind am
// Rotor/Log-Panel, das beim Profilwechsel zwischen Fenstern wandert), steht
// der Qt-Besitzer danach auf dem neuen Fenster, der Windows-Besitzer aber
// noch auf dem alten. Stirbt das alte (ein schwebendes Applet-Fenster, das
// beim Wechsel zurueckgedockt wird), findet Qts Aufraeumschleife das
// Logbuch nicht mehr -- sie fragt nach Qt-Besitzern -- und Windows nimmt
// es mit.
//
// Der Schutz: kurz BEVOR irgendein Top-Level-Fenster sein natives Handle
// verliert (QPlatformSurfaceEvent::SurfaceAboutToBeDestroyed, geschickt
// aus QWindowPrivate::destroy vor dem delete des Plattformfensters),
// jedes Fenster suchen, dessen WINDOWS-Besitzer es ist, und den Besitzer
// auf den aktuellen Qt-Besitzer umstellen -- oder auf keinen. Das ist
// dasselbe SetWindowLongPtr, das Qt selbst beim Anzeigen macht.
//
// Auf anderen Plattformen ist das ein leerer Schalter. Jede Umstellung
// steht im Log ("[OwnerGuard]"), damit man sieht, ob das die Ursache war.
// =================================================================

#pragma once

class QObject;
class QWidget;

namespace Longpath {

/// Haengt den Schutz an die Anwendung. Einmal rufen, nach dem Anlegen der
/// QApplication. `parent` besitzt das Aufsichtsobjekt (nullptr: lebt bis
/// zum Programmende).
void installOwnedWindowGuard(QObject* parent = nullptr);

/// Windows: true, wenn Qt das Fenster fuer offen haelt, Windows sein Handle
/// aber nicht mehr kennt (extern zerstoert, siehe oben). Ein solches Fenster
/// laesst sich mit show() nicht mehr oeffnen -- Qt sieht "schon sichtbar".
/// Abhilfe: hide(), windowHandle()->destroy(), dann show(). Anderswo immer
/// false.
bool nativeWindowIsDead(const QWidget* w);

} // namespace Longpath
