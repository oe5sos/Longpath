// SPDX-License-Identifier: GPL-3.0-or-later
// =================================================================
// src/gui/widgets/GuardedScrollArea.h  (Longpath)
// =================================================================
// Longpath-original. No Thetis port.
//
// Ein QScrollArea mit widgetResizable, das nicht an sich selbst
// erstickt.
//
// Der Fall (2026-12-12, Windows-Probebau 0.11.2, Absturz beim Start,
// 0xc00000fd = Stapelueberlauf): Der Rollbereich der Applet-Spalte
// haelt das AppletGrid. Qt rechnet bei jeder Groessenaenderung des
// Inhalts die Rollbalken neu (QScrollAreaPrivate::updateScrollBars),
// fragt dabei heightForWidth() des Inhalts und stellt ihn auf diese
// Hoehe -- das schickt dem Inhalt ein QResizeEvent, das wieder in
// QScrollArea::eventFilter landet. Wenn heightForWidth() des Inhalts
// bei gleicher Breite einmal 1809 und einmal 1765 liefert (im
// Speicherabzug: Breite 1210 fest, Hoehe im Wechsel, 19718 Runden, 40
// MB Stapel), hoert das nie auf. Auf dem Mac blieb es still, weil dort
// die Rollbalken ueberlagert werden und die Breite nicht anfassen.
//
// Der Schutz: die Tiefe dieser einen Kette zaehlen. Ab kMaxDepth
// ineinandergeschachtelten Runden wird das Resize-Ereignis des Inhalts
// nicht mehr an Qt weitergegeben; die aeusseren Runden laufen
// dahinter ganz normal zu Ende und setzen die Rollbalken nach der
// zuletzt gesetzten Groesse. Ein gesundes Layout kommt nach zwei, drei
// Runden zur Ruhe und merkt nichts davon.
//
// Das ist ein Netz, keine Ursachenbehebung: wer schwingt, soll im Log
// stehen (einmal je Rollbereich), damit die Ursache gefunden werden
// kann statt dass sie verschwindet.
// =================================================================

#pragma once

#include <QDebug>
#include <QEvent>
#include <QLoggingCategory>
#include <QMetaObject>
#include <QScrollArea>

namespace Longpath {

class GuardedScrollArea : public QScrollArea
{
public:
    /// Ab dieser Verschachtelungstiefe wird nicht mehr nachgerechnet.
    /// Gesund sind 2 bis 3 (Groesse, Rollbalken, noch einmal Groesse).
    static constexpr int kMaxDepth = 8;

    explicit GuardedScrollArea(QWidget* parent = nullptr)
        : QScrollArea(parent) {}

    /// Wie oft die Kette gekappt wurde (fuer den Pruefstand).
    int trips() const { return m_trips; }
    /// Die groesste Tiefe, die je erreicht wurde.
    int deepest() const { return m_deepest; }

protected:
    bool eventFilter(QObject* o, QEvent* e) override
    {
        if (o != widget() || e->type() != QEvent::Resize) {
            return QScrollArea::eventFilter(o, e);
        }
        if (m_depth >= kMaxDepth) {
            ++m_trips;
            if (!m_logged) {
                m_logged = true;
                qCWarning(category())
                    << "Rollbereich schwingt: Inhalt"
                    << (widget() ? widget()->metaObject()->className() : "?")
                    << (widget() ? widget()->size() : QSize())
                    << "Sicht" << viewport()->size()
                    << "- Kette bei Tiefe" << m_depth << "gekappt";
            }
            return false;
        }
        ++m_depth;
        if (m_depth > m_deepest) { m_deepest = m_depth; }
        const bool handled = QScrollArea::eventFilter(o, e);
        --m_depth;
        return handled;
    }

private:
    static const QLoggingCategory& category()
    {
        static const QLoggingCategory c("longpath.rollbereich");
        return c;
    }

    int  m_depth   = 0;
    int  m_deepest = 0;
    int  m_trips   = 0;
    bool m_logged  = false;
};

} // namespace Longpath
