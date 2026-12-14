// SPDX-License-Identifier: GPL-3.0-or-later
// no-port-check: Longpath-eigen.
//
// =================================================================
// src/gui/widgets/BakenAnzeige.h  (Longpath)
// =================================================================
//
// Die zwei Anzeigen des Bakenmonitors (Entwurf A, Betreiber 2026-12-08):
//
//   BakenKarte -- die Azimutalkarte um den eigenen Standort mit den 18
//                 Baken darauf.  Punktgroesse = wie viele der vier
//                 Leistungsstufen ankommen, blasser = aelter,
//                 Kreis = nicht gehoert, Kreuz = abgeschaltet,
//                 Ring und Strich zur Mitte = sendet gerade.
//
//   BakenListe -- die Gehoerten, staerkste zuerst, darunter in einer
//                 Zeile, wer nicht zu hoeren oder abgeschaltet ist.
//                 Was nicht hinpasst, wird gezaehlt statt abgeschnitten.
//
// Beide zeigen nur, was ihnen gegeben wird (Bakenansicht::baue).
// =================================================================
// Modification history (Longpath):
//   2026-12-08 -- Neu. Martin Fischer (OE5SOS), AI-assisted via
//                 Anthropic Claude (Claude Code).
// =================================================================

#pragma once

#include "core/BakenAnsicht.h"

#include <QPointF>
#include <QStringList>
#include <QVector>
#include <QWidget>

namespace Longpath {

class AzimutalKarteWidget;

class BakenKarte : public QWidget {
    Q_OBJECT

public:
    explicit BakenKarte(QWidget* parent = nullptr);

    /// Die Mitte der Karte.  Ungueltig: die Karte sagt das selbst.
    void setHeim(const QString& locator);
    void setStand(const QVector<Bakenansicht::Zeile>& zeilen, int band);

    /// Fuer Pruefstaende: die Rufzeichen, die beim letzten Zeichnen
    /// beschriftet wurden.
    QStringList beschriftetForTest() const;

    QSize sizeHint() const override { return {520, 520}; }
    QSize minimumSizeHint() const override { return {220, 220}; }

protected:
    void resizeEvent(QResizeEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private:
    class Ebene;

    AzimutalKarteWidget* m_karte{nullptr};
    Ebene* m_ebene{nullptr};
};

class BakenListe : public QWidget {
    Q_OBJECT

public:
    explicit BakenListe(QWidget* parent = nullptr);

    void setStand(const QVector<Bakenansicht::Zeile>& zeilen, int band);

    /// Fuer Pruefstaende: die Zeilen des letzten Zeichnens (Rufzeichen),
    /// wie viele Gehoerte nicht mehr hinpassten, und die Zeilen darunter.
    QStringList zeilenForTest() const { return m_gezeigt; }
    int weitereForTest() const { return m_weitere; }
    QStringList fussForTest() const { return m_fuss; }

    QSize sizeHint() const override { return {360, 440}; }
    QSize minimumSizeHint() const override { return {230, 150}; }

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QVector<Bakenansicht::Zeile> m_zeilen;
    int m_band{0};

    QStringList m_gezeigt;
    QStringList m_fuss;
    int m_weitere{0};
};

} // namespace Longpath
