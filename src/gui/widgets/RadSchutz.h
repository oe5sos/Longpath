// SPDX-License-Identifier: GPL-3.0-or-later
// =================================================================
// src/gui/widgets/RadSchutz.h  (Longpath)
// =================================================================
// Longpath-original. No Thetis port.
//
// Das Mausrad gehoert der Seite, nicht dem Regler, ueber dem der
// Zeiger zufaellig steht. Am 2026-12-13 gesehen: beim Scrollen im
// Kanalzug wanderten Regler und die Charakter-Liste mit, ohne dass es
// jemand merkte.
//
// Ein Filter fuer alles unterhalb eines Fensters statt eigener
// Widget-Klassen: die Seiten werden bei jedem Profilwechsel neu
// gebaut, und die uebernommenen Aether-Panels bringen eigene Regler
// und Listen mit. Rollbalken und eine aufgeklappte Liste bleiben
// drehbar, die Kurven mit eigener Radgeste auch.
// =================================================================

#pragma once

#include <QAbstractItemView>
#include <QAbstractSlider>
#include <QAbstractSpinBox>
#include <QApplication>
#include <QComboBox>
#include <QEvent>
#include <QScrollBar>
#include <QWidget>

namespace Longpath {

class RadSchutz : public QObject
{
public:
    explicit RadSchutz(QWidget* root) : QObject(root), m_root(root)
    {
        qApp->installEventFilter(this);
    }

    bool eventFilter(QObject* o, QEvent* e) override
    {
        if (e->type() != QEvent::Wheel || !o->isWidgetType()) { return false; }
        auto* w = static_cast<QWidget*>(o);
        if (!m_root->isAncestorOf(w)) { return false; }

        if (qobject_cast<QScrollBar*>(w) != nullptr) { return false; }
        if (auto* combo = qobject_cast<QComboBox*>(w)) {
            if (combo->view()->isVisible()) { return false; }
        } else if (qobject_cast<QAbstractSlider*>(w) == nullptr
                   && qobject_cast<QAbstractSpinBox*>(w) == nullptr) {
            return false;
        }
        // Nicht annehmen: Qt reicht das Ereignis an die Eltern weiter,
        // und der Rollbereich darunter scrollt wie erwartet.
        e->ignore();
        return true;
    }

private:
    QWidget* m_root;
};

} // namespace Longpath
