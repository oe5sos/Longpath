// SPDX-License-Identifier: GPL-3.0-or-later
// Siehe OwnedWindowGuard.h fuer Herleitung und Quellen.

#include "gui/OwnedWindowGuard.h"

#include <QCoreApplication>
#include <QDebug>
#include <QEvent>
#include <QGuiApplication>
#include <QObject>
#include <QWidget>
#include <QWindow>
#include <QtGui/qevent.h>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace Longpath {

namespace {

#ifdef Q_OS_WIN
// Stellt jedes Fenster, dessen Windows-Besitzer `dying` ist, auf seinen
// aktuellen Qt-Besitzer um (oder auf keinen). Gibt die Anzahl zurueck.
int handOverOwnedWindows(QWindow* dying)
{
    const HWND dyingHwnd = reinterpret_cast<HWND>(dying->winId());
    int moved = 0;
    const QWindowList all = QGuiApplication::allWindows();
    for (QWindow* w : all) {
        if (w == dying || !w->isTopLevel() || !w->handle()) { continue; }
        const HWND h = reinterpret_cast<HWND>(w->winId());
        if (GetWindow(h, GW_OWNER) != dyingHwnd) { continue; }

        // Der Qt-Besitzer, falls es einen anderen gibt und er ein Handle hat.
        HWND next = nullptr;
        QWindow* qtOwner = w->transientParent();
        if (qtOwner && qtOwner != dying && qtOwner->handle()) {
            next = reinterpret_cast<HWND>(qtOwner->winId());
        }
        SetWindowLongPtrW(h, GWLP_HWNDPARENT, reinterpret_cast<LONG_PTR>(next));
        ++moved;
        qWarning().noquote()
            << "[OwnerGuard]" << w->objectName() << "gehoerte noch"
            << dying->objectName() << "-> jetzt"
            << (qtOwner && next ? qtOwner->objectName() : QStringLiteral("keinem"));
    }
    return moved;
}
#endif

class OwnedWindowGuard final : public QObject
{
public:
    using QObject::QObject;

    bool eventFilter(QObject* obj, QEvent* ev) override
    {
#ifdef Q_OS_WIN
        if (ev->type() != QEvent::PlatformSurface) { return false; }
        const auto* pe = static_cast<QPlatformSurfaceEvent*>(ev);
        if (pe->surfaceEventType() != QPlatformSurfaceEvent::SurfaceAboutToBeDestroyed) {
            return false;
        }
        auto* dying = qobject_cast<QWindow*>(obj);
        if (!dying || !dying->isTopLevel() || !dying->handle()) { return false; }
        handOverOwnedWindows(dying);
#else
        Q_UNUSED(obj);
        Q_UNUSED(ev);
#endif
        return false;   // nur mitlesen
    }
};

} // namespace

void installOwnedWindowGuard(QObject* parent)
{
#ifdef Q_OS_WIN
    auto* guard = new OwnedWindowGuard(parent ? parent : QCoreApplication::instance());
    QCoreApplication::instance()->installEventFilter(guard);
#else
    Q_UNUSED(parent);
#endif
}

bool nativeWindowIsDead(const QWidget* w)
{
#ifdef Q_OS_WIN
    QWindow* wh = w ? w->windowHandle() : nullptr;
    if (!wh || !wh->handle()) { return false; }   // nie angelegt: nicht "tot"
    return !IsWindow(reinterpret_cast<HWND>(wh->winId()));
#else
    Q_UNUSED(w);
    return false;
#endif
}

} // namespace Longpath
