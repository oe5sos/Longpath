// no-port-check: Longpath-original.
// =================================================================
// src/gui/LongpathRahmen.cpp  (Longpath)
// =================================================================
// Modification history (Longpath):
//   2026-12-13 — Original fuer Longpath von Martin Fischer (OE5SOS),
//                KI-gestuetzt ueber Anthropic Claude (Claude Code).
// =================================================================

#include "gui/LongpathRahmen.h"

#include "gui/FramelessResizer.h"
#include "gui/StyleConstants.h"
#include "gui/WindowChrome.h"

#include <QDialog>
#include <QEvent>
#include <QPainter>
#include <QPointer>

namespace Longpath {

namespace {

constexpr const char* kTitelleiste = "longpathRahmenLeiste";

WindowTitleBar* leisteVon(const QWidget* w)
{
    return w ? w->findChild<WindowTitleBar*>(QLatin1String(kTitelleiste),
                                             Qt::FindDirectChildrenOnly)
             : nullptr;
}

// Haelt die Leiste oben, malt die Platte und reicht den Titel nach.
class RahmenWaechter : public QObject {
public:
    RahmenWaechter(QWidget* fenster, WindowTitleBar* leiste)
        : QObject(fenster), m_fenster(fenster), m_leiste(leiste) {}

protected:
    bool eventFilter(QObject* o, QEvent* e) override
    {
        if (o != m_fenster || !m_leiste) { return false; }
        switch (e->type()) {
        case QEvent::Resize:
        case QEvent::Show:
            m_leiste->setGeometry(0, 0, m_fenster->width(), m_leiste->height());
            m_leiste->raise();
            break;
        case QEvent::WindowTitleChange:
            m_leiste->setTitle(m_fenster->windowTitle());
            break;
        case QEvent::Paint: {
            // Unter dem, was das Fenster selbst malt: Platte zuerst.
            QPainter p(m_fenster);
            Style::paintWindowPlate(p, m_fenster->rect());
            break;
        }
        default:
            break;
        }
        return false;
    }

private:
    QPointer<QWidget> m_fenster;
    QPointer<WindowTitleBar> m_leiste;
};

} // namespace

bool LongpathRahmen::hatRahmen(const QWidget* w)
{
    return leisteVon(w) != nullptr;
}

bool LongpathRahmen::rahmenSetzen(QWidget* w)
{
    if (w == nullptr || !w->isWindow()) { return false; }
    if (qobject_cast<QDialog*>(w) == nullptr) { return false; }
    if (hatRahmen(w)) { return false; }
    if (w->property("longpathEigenerRahmen").toBool()) { return false; }
    // Nur eigene Klassen: Qt-Dialoge (Datei, Farbe, Meldung) bleiben.
    if (!QByteArray(w->metaObject()->className()).startsWith("Longpath::")) { return false; }

    const Qt::WindowFlags f = w->windowFlags();
    const Qt::WindowType typ = Qt::WindowType(int(f) & int(Qt::WindowType_Mask));
    if (typ != Qt::Dialog && typ != Qt::Window) { return false; }
    if (f.testFlag(Qt::FramelessWindowHint)) { return false; }
    if (f.testFlag(Qt::Popup) || f.testFlag(Qt::Tool) || f.testFlag(Qt::Sheet)) { return false; }

    w->setWindowFlags(f | Qt::FramelessWindowHint);

    auto* leiste = new WindowTitleBar(w->windowTitle(), w);
    leiste->setObjectName(QLatin1String(kTitelleiste));
    leiste->setDockVisible(false);
    leiste->setLockKey(QStringLiteral("Dlg_%1").arg(
        QString::fromLatin1(w->metaObject()->className()).section(QLatin1String("::"), -1)));
    QObject::connect(leiste, &WindowTitleBar::closeRequested, w, [w]() { w->close(); });

    // Platz fuer die Leiste: das Layout des Fensters rueckt nach unten.
    const QMargins m = w->contentsMargins();
    w->setContentsMargins(m.left(), m.top() + leiste->height(), m.right(), m.bottom());
    leiste->setGeometry(0, 0, w->width(), leiste->height());

    w->installEventFilter(new RahmenWaechter(w, leiste));
    FramelessResizer::install(w, 6, leiste->height());
    return true;
}

bool LongpathRahmen::eventFilter(QObject* o, QEvent* e)
{
    if (e->type() == QEvent::Polish && o->isWidgetType()) {
        rahmenSetzen(static_cast<QWidget*>(o));
    }
    return QObject::eventFilter(o, e);
}

} // namespace Longpath
