// SPDX-License-Identifier: GPL-3.0-or-later
//
// Longpath-eigen, kein Port.
//
//   2026-11-25 — Neu angelegt (Betreiber: "deutlich anzeigen"): ein Kiwi,
//                der weg ist, soll nicht wie ein haengendes Bild aussehen.
//   2026-12-01 — reasonTitle(): der Grund des Servers statt nur
//                "Verbindungsfehler" (Betreiber: Tageslimit von witikiwi).

#pragma once

#include <QString>
#include <QWidget>

class QLabel;
class QPushButton;

namespace Longpath {

// Liegt ueber dem Bild eines Kiwi-Streifens: das Bild abgedunkelt, gross der
// Grund und ein Knopf, um einen anderen Kiwi zu waehlen. Entscheidet nichts
// selbst -- der Aufrufer setzt die Ueberschrift (leer = weg).
class KiwiLostOverlay : public QWidget {
    Q_OBJECT

public:
    explicit KiwiLostOverlay(QWidget* parent);

    // title leer: Anzeige weg. detail steht als Hinweis beim Ueberfahren.
    void setLost(const QString& title, const QString& detail = QString());
    bool isLost() const { return !m_title.isEmpty(); }
    QString title() const { return m_title; }
    QPushButton* chooseButtonForTest() const { return m_choose; }

    // Kurzer Titel fuer eine Absage des Servers: reason ist der Schluessel
    // aus KiwiSdrClient::stateChanged ("ip_limit=120", "badp=1" ...). Ohne
    // bekannten Schluessel der ganze Text von detail, ohne beides
    // leer -- dann bleibt es beim allgemeinen Titel des Aufrufers.
    static QString reasonTitle(const QString& reason, const QString& detail);
    // Hoehe, die Titel und Knopf bei dieser Breite ganz brauchen (0 = weg).
    int benoetigteHoehe(int breite) const;

signals:
    void chooseRequested();

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    void passeKnopfAn();

    QString m_title;
    QLabel* m_label{nullptr};
    QPushButton* m_choose{nullptr};
};

} // namespace Longpath
