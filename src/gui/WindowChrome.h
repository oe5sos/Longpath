// SPDX-License-Identifier: GPL-3.0-or-later
//
// =================================================================
// src/gui/WindowChrome.h  (Longpath)
// =================================================================
//
// Titelleiste und Anfasser fuer rahmenlose Fenster.
//
// Strukturell nach dem Vorbild von AetherSDR
// src/gui/FloatingContainerWindow.{h,cpp} [@31b2958], das dieselben
// zwei Teile — eine Leiste zum Ziehen und einen Anfasser zum
// Groessenaendern — als Kopf eines rahmenlosen Fensters fuehrt.
//   Copyright (C) 2024-2026  Jeremy (KK7GWY) / AetherSDR contributors
//       per https://github.com/ten9876/AetherSDR (GPLv3; siehe LICENSE
//       und den Ueber-Dialog fuer die aktuelle Mitwirkendenliste)
//
// Modification history (Longpath)
//   2026-08-20  Martin Fischer (OE5SOS), mit Claude (Opus 5) —
//               Neu angelegt. Bis dahin trugen die eigenen Fenster den
//               Rahmen des Betriebssystems; sie liessen sich nur an
//               dessen grauer Leiste ziehen und hatten keinen sichtbaren
//               Anfasser. Der Betreiber hat ueber Tage hinweg wiederholt
//               verlangt, dass sich JEDES Fenster an der eigenen oberen
//               Leiste in alle vier Richtungen schieben und unten rechts
//               in x und y groesser und kleiner ziehen laesst — so wie
//               in der Vorlage und bei AetherSDR.
// =================================================================

#pragma once

#include <QWidget>

class QPushButton;

class QLabel;

namespace Longpath {

// ── Die obere Leiste ────────────────────────────────────────────────
//
// Sie ist der Griff, an dem das ganze Fenster haengt. Ein Druck darauf
// beginnt den Zug, das Loslassen beendet ihn; dazwischen folgt das
// Fenster dem Zeiger — nach rechts, nach links, hinauf und hinunter,
// ohne Anschlag.
//
// Links steht ein farbiger Strich. Das ist keine Zierde: in der Vorlage
// markiert er, wo man anfassen darf, und der Betreiber hat ihn
// ausdruecklich als Vorbild genannt („oder wie bei [der Vorlage] der gelbe
// strich"). Ein Fenster ohne diese Marke sieht aus wie eines, das man
// nicht anfassen kann.
class WindowTitleBar : public QWidget {
    Q_OBJECT
public:
    explicit WindowTitleBar(const QString& title, QWidget* parent = nullptr);

    void setTitle(const QString& title);

    // ── Das Schloss ──────────────────────────────────────────────────
    //
    // Der Betreiber, 2026-08-20, nachdem der abgeloeste Panadapter
    // endlich schwebte: „das schloss fehlt dann zum fixieren". Die Vorlage
    // setzt in jeden Fensterkopf ein Schloss; ein verriegeltes Fenster
    // bleibt, wo es steht, und behaelt seine Groesse.
    //
    // Der Zustand wird unter `key` in den Einstellungen gemerkt, damit
    // ein festgestelltes Fenster nach dem Neustart festgestellt bleibt
    // — sonst waere das Feststellen eine Geste, die jeder Neustart
    // zurueckdreht.
    /// Ein Bedienteil des Applets in diese Leiste legen -- vor die
    /// Knoepfe. Siehe AppletWidget::kopfleistenWidget().
    void setKopfWidget(QWidget* w);
    void setLockKey(const QString& key);
    bool isLocked() const { return m_locked; }
    void setLocked(bool on);

signals:
    void lockedChanged(bool locked);
    /// Ein Zug am Fensterkopf ist zu Ende -- mit der Stelle, an der
    /// losgelassen wurde. Wer wissen will, WORUEBER das Fenster
    /// abgelegt wurde (Kombi-Feld), haengt sich hier an.
    void zugEndeBei(const QPoint& globalPos);

public:

    // Doppelklick auf die Leiste heisst „andocken", nicht „maximieren".
    // Ein abgeloestes Fenster gehoert eigentlich in die Spalte zurueck;
    // das ist die Bewegung, die man erwartet.
signals:
    void closeRequested();
    void dockRequested();
    /// Das Zahnrad wurde gedrueckt. Siehe `setOptionsVisible`.
    void optionsRequested();

public:
    // ── Das Zahnrad im Kopf (2026-10-31) ─────────────────────────────
    //
    // Betreiber: „bei der frequenz noch immer keine optionen" -- mit
    // einem Bildschirmfoto, auf dem das Frequenz-Panel als
    // SCHWEBENDES Fenster steht.
    //
    // Am selben Tag war `FrequencyApplet::hasExtendedSettings()` auf
    // true gesetzt worden, und in der Applet-SPALTE erscheint das
    // Zahnrad seither (`GridCellWidget.cpp:235`). Diese Titelleiste
    // kannte aber gar keinen solchen Knopf: ein Applet, das der
    // Betreiber aus der Spalte herausgezogen hat, kam damit nicht
    // mehr an seine eigenen Optionen.
    //
    // Vorgabe aus: nur wer `hasExtendedSettings()` meldet, bekommt
    // ihn. Platz: vor Schloss/Zoom/Andocken/Schliessen, damit das
    // Kreuz ganz rechts bleibt, wo es hingehoert.
    void setOptionsVisible(bool on);
    /// Den Andock-Pfeil ausblenden und den Doppelklick stillegen
    /// (2026-12-13): fuer Dialoge im Longpath-Rahmen, die keine Spalte
    /// haben, in die sie zurueck koennten (siehe LongpathRahmen.h).
    void setDockVisible(bool on);

public:
    // ── Volle Groesse ────────────────────────────────────────────────
    //
    // Der Betreiber am 2026-09-17: "man sollte auch immer das fenster
    // auf die volle größe anpassen können, geht aber so nicht." Ein
    // schwebendes Fenster hat keinen macOS-Zoomknopf (rahmenlos), der
    // Doppelklick auf die Leiste dockt an (siehe oben), und Kante
    // oder Anfasser bis an den Bildschirmrand zu ziehen ist Arbeit,
    // keine Geste. Darum ein eigener Knopf ⤢: einmal klicken fuellt
    // den nutzbaren Bildschirm (ohne Menueleiste und Dock), noch einmal
    // stellt die vorige Lage und Groesse wieder her. Festgestellt
    // (Schloss) heisst auch hier: keine Groessenaenderung.
    bool isZoomed() const { return m_zoomed; }
    void toggleZoom();

protected:
    void mousePressEvent(QMouseEvent* ev) override;
    void mouseMoveEvent(QMouseEvent* ev) override;
    void mouseReleaseEvent(QMouseEvent* ev) override;
    void mouseDoubleClickEvent(QMouseEvent* ev) override;

private:
    void applyLockVisuals();

    QPushButton* m_optionsBtn{nullptr};
    QPushButton* m_dockBtn{nullptr};
    bool         m_dockErlaubt{true};

    QLabel*      m_label{nullptr};
    QPushButton* m_lockBtn{nullptr};
    QPushButton* m_zoomBtn{nullptr};
    QString      m_lockKey;
    bool         m_locked{false};
    bool         m_zoomed{false};
    QRect        m_geometryBeforeZoom;
};

// ── Der Anfasser unten rechts ───────────────────────────────────────
//
// FramelessResizer horcht schon auf alle Kanten, aber unsichtbar: man
// muss die Ecke erst finden. Dieser Anfasser macht sie sichtbar — drei
// Schraegstriche, wie sie jedes Fenstersystem dort zeichnet — und
// nimmt den Zug selbst entgegen, damit er auch dann greift, wenn der
// Inhalt bis in die Ecke reicht und die Maus vorher abfaengt.
//
// Er zieht in beide Achsen zugleich: nach rechts und nach unten
// groesser, nach links und nach oben kleiner.
class ResizeGrip : public QWidget {
    Q_OBJECT
public:
    explicit ResizeGrip(QWidget* parent = nullptr);

    /// Verriegelt: der Anfasser wird blass und nimmt keinen Zug mehr an.
    void setLocked(bool on);

protected:
    void paintEvent(QPaintEvent* ev) override;
    void mousePressEvent(QMouseEvent* ev) override;
    void mouseMoveEvent(QMouseEvent* ev) override;
    void mouseReleaseEvent(QMouseEvent* ev) override;

private:
    bool   m_locked{false};
    bool   m_dragging{false};
    QPoint m_pressGlobal;
    QSize  m_startSize;
};

// Haengt den Anfasser unten rechts in ein Fenster und haelt ihn dort,
// auch wenn sich die Groesse aendert. Gibt den Anfasser zurueck.
ResizeGrip* attachResizeGrip(QWidget* window);

} // namespace Longpath
