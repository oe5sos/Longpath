// SPDX-License-Identifier: GPL-3.0-or-later
// no-port-check: Longpath-eigen, siehe BakenAnzeige.h.
//
// =================================================================
// src/gui/widgets/BakenAnzeige.cpp  (Longpath)
// =================================================================
// Modification history (Longpath):
//   2026-12-08 -- Neu. Martin Fischer (OE5SOS), AI-assisted via
//                 Anthropic Claude (Claude Code).
// =================================================================

#include "gui/widgets/BakenAnzeige.h"

#include "core/Bakenplan.h"
#include "core/Maidenhead.h"
#include "gui/StyleConstants.h"
#include "gui/widgets/AzimutalKarteWidget.h"

#include <QPainter>
#include <QPainterPath>
#include <QResizeEvent>

#include <algorithm>
#include <cmath>

namespace Longpath {

namespace {

using Bakenansicht::Feld;
using Bakenansicht::Zeile;
using Bakenansicht::Zustand;

constexpr int kZeilenHoehe = 23;
constexpr int kKopfHoehe = 20;
// Zwei Groessen von der Schriftleiter: die Werte und alles Beiwerk.
constexpr int kSchriftWert = 13;
constexpr int kSchriftKlein = 11;

QColor rolle(const char* farbe) { return QColor(Style::hexRole(farbe)); }

QColor bandFarbe(int band)
{
    return AzimutalKarteWidget::bandFarbe(Bakenplan::bandName(band));
}

/// Blasser, je aelter die Messung ist.
double deckung(qint64 alterMs)
{
    if (alterMs <= 3 * 60 * 1000) { return 1.0; }
    if (alterMs <= 15 * 60 * 1000) { return 0.72; }
    return 0.45;
}

QFont schrift(const QFont& basis, int px, bool fett = false)
{
    QFont f = basis;
    f.setPixelSize(px);
    f.setBold(fett);
    return f;
}

void text(QPainter& p, const QRectF& r, const QString& t, const QColor& c, int px,
          int flags = Qt::AlignLeft | Qt::AlignVCenter, bool fett = false)
{
    p.setFont(schrift(p.font(), px, fett));
    p.setPen(c);
    p.drawText(r, flags,
               p.fontMetrics().elidedText(t, Qt::ElideRight, int(std::ceil(r.width()))));
}

/// Vier Stufen = die vier Striche (100 / 10 / 1 / 0,1 W).
void balken(QPainter& p, const QRectF& r, int striche, const QColor& farbe, double alpha)
{
    constexpr double kLuecke = 2.0;
    const double w = (r.width() - 3 * kLuecke) / 4.0;
    p.setPen(Qt::NoPen);
    for (int i = 0; i < 4; ++i) {
        QColor c = (i < striche) ? farbe : rolle(Style::kBorder);
        c.setAlphaF(i < striche ? alpha : 0.8);
        p.setBrush(c);
        const double h = r.height() * (0.55 + 0.15 * i);
        p.drawRoundedRect(QRectF(r.left() + i * (w + kLuecke), r.bottom() - h, w, h), 1, 1);
    }
}

QString alterText(qint64 alterMs)
{
    if (alterMs < 60 * 1000) { return QStringLiteral("now"); }
    return QStringLiteral("%1 min").arg(alterMs / (60 * 1000));
}

} // namespace

// ── Die Ebene ueber der Karte ───────────────────────────────────────

class BakenKarte::Ebene : public QWidget {
public:
    Ebene(AzimutalKarteWidget* karte)
        : QWidget(karte), m_karte(karte)
    {
        setAttribute(Qt::WA_TransparentForMouseEvents);
    }

    QVector<Zeile> zeilen;
    int band{0};
    QStringList beschriftet;

protected:
    void paintEvent(QPaintEvent*) override
    {
        beschriftet.clear();
        if (!m_karte->hasHome()) { return; }

        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QColor hell = rolle(Style::kGlassSelText);
        const QColor grau = rolle(Style::kTextTertiary);

        // Die Orte zuerst: Mitte, und wer gerade sendet.
        QVector<QPointF> ort(zeilen.size());
        int jetzt = -1;
        for (int i = 0; i < zeilen.size(); ++i) {
            double lat = 0.0;
            double lon = 0.0;
            calculateLatLonFromGridSquare(
                QString::fromLatin1(
                    Bakenplan::baken()[static_cast<size_t>(zeilen[i].bake)].locator),
                lat, lon);
            ort[i] = m_karte->ortBildpunkt(lat, lon);
            if (zeilen[i].band[static_cast<size_t>(band)].jetzt) { jetzt = i; }
        }

        if (jetzt >= 0) {
            p.setPen(QPen(QColor(255, 255, 255, 120), 1.0, Qt::DashLine));
            p.drawLine(m_karte->heimBildpunkt(), ort[jetzt]);
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(hell, 1.4));
            p.drawEllipse(ort[jetzt], 11, 11);
        }

        QVector<QRectF> belegt;
        QVector<int> schilder;
        for (int i = 0; i < zeilen.size(); ++i) {
            const Feld& f = zeilen[i].band[static_cast<size_t>(band)];
            const QPointF q = ort[i];
            switch (f.zustand) {
            case Zustand::Aus:
                p.setPen(QPen(QColor(150, 150, 156, 150), 1.2));
                p.drawLine(q + QPointF(-3, -3), q + QPointF(3, 3));
                p.drawLine(q + QPointF(-3, 3), q + QPointF(3, -3));
                break;
            case Zustand::Offen:
                p.setPen(Qt::NoPen);
                p.setBrush(QColor(170, 170, 176, 150));
                p.drawEllipse(q, 1.8, 1.8);
                break;
            case Zustand::Nichts:
                p.setPen(QPen(QColor(170, 170, 176, 170), 1.1));
                p.setBrush(QColor(0, 0, 0, 120));
                p.drawEllipse(q, 3.6, 3.6);
                break;
            case Zustand::Gehoert: {
                QColor c = bandFarbe(band);
                QColor hof = c;
                hof.setAlphaF(0.22 * deckung(f.alterMs));
                p.setPen(Qt::NoPen);
                p.setBrush(hof);
                p.drawEllipse(q, 5.0 + 2.2 * f.striche, 5.0 + 2.2 * f.striche);
                c.setAlphaF(deckung(f.alterMs));
                p.setBrush(c);
                p.setPen(QPen(QColor(0, 0, 0, 200), 1.0));
                p.drawEllipse(q, 2.6 + 1.0 * f.striche, 2.6 + 1.0 * f.striche);
                break;
            }
            }
            belegt.push_back(QRectF(q.x() - 6, q.y() - 6, 12, 12));
            if (f.zustand == Zustand::Gehoert || i == jetzt) { schilder.push_back(i); }
        }

        // Namen: wer gerade sendet, dann nach Staerke.
        auto wert = [&](int i) {
            const Feld& f = zeilen[i].band[static_cast<size_t>(band)];
            if (i == jetzt) { return 100; }
            return f.zustand == Zustand::Gehoert ? 10 + f.striche : 0;
        };
        std::stable_sort(schilder.begin(), schilder.end(),
                         [&](int a, int b) { return wert(a) > wert(b); });

        p.setFont(schrift(p.font(), kSchriftKlein, true));
        const QFontMetricsF fm(p.font());
        QVector<QRectF> schriften;
        for (int i : std::as_const(schilder)) {
            const Feld& f = zeilen[i].band[static_cast<size_t>(band)];
            const QPointF q = ort[i];
            const QString t = zeilen[i].call;
            const double w = fm.horizontalAdvance(t) + 2;
            const double h = fm.height();
            const QRectF kandidaten[] = {
                {q.x() + 9, q.y() - h / 2, w, h}, {q.x() - 9 - w, q.y() - h / 2, w, h},
                {q.x() - w / 2, q.y() - 10 - h, w, h}, {q.x() - w / 2, q.y() + 10, w, h},
                {q.x() + 8, q.y() - h - 4, w, h}, {q.x() + 8, q.y() + 4, w, h},
            };
            // Wer gerade sendet oder alle vier Striche hat, bekommt seinen
            // Namen notfalls ueber einen Nachbarpunkt -- nie ueber eine
            // andere Schrift.
            const bool wichtig = i == jetzt || f.striche == 4;
            bool gesetzt = false;
            for (int gang = 0; gang < (wichtig ? 2 : 1) && !gesetzt; ++gang) {
                for (const QRectF& r : kandidaten) {
                    bool frei = QRectF(rect()).contains(r);
                    if (gang == 0) {
                        for (const QRectF& x : std::as_const(belegt)) {
                            if (x.intersects(r) && !x.contains(q)) { frei = false; }
                        }
                    }
                    for (const QRectF& x : std::as_const(schriften)) {
                        if (x.intersects(r)) { frei = false; }
                    }
                    if (!frei) { continue; }
                    p.setPen(QColor(0, 0, 0, 220));
                    p.drawText(r.translated(1, 1), Qt::AlignCenter, t);
                    p.setPen(f.zustand == Zustand::Gehoert || i == jetzt ? hell : grau);
                    p.drawText(r, Qt::AlignCenter, t);
                    schriften.push_back(r);
                    beschriftet << t;
                    gesetzt = true;
                    break;
                }
            }
        }
    }

private:
    AzimutalKarteWidget* m_karte;
};

BakenKarte::BakenKarte(QWidget* parent)
    : QWidget(parent)
{
    m_karte = new AzimutalKarteWidget(this);
    m_ebene = new Ebene(m_karte);
}

void BakenKarte::setHeim(const QString& locator)
{
    if (!isValidGridSquare(locator)) {
        m_karte->clearHome();
    } else {
        double lat = 0.0;
        double lon = 0.0;
        calculateLatLonFromGridSquare(locator, lat, lon);
        // Ohne Locator-Schrift in der Mitte: dort liegen die nahen Baken.
        m_karte->setHome(lat, lon);
    }
    m_ebene->update();
}

void BakenKarte::setStand(const QVector<Bakenansicht::Zeile>& zeilen, int band)
{
    m_ebene->zeilen = zeilen;
    m_ebene->band = std::clamp(band, 0, Bakenplan::kBaender - 1);
    m_ebene->update();
}

QStringList BakenKarte::beschriftetForTest() const
{
    return m_ebene->beschriftet;
}

void BakenKarte::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    // Ist die Breite das Mass, fehlt der Karte um einen halben Punkt der
    // Platz fuer „270°". Darum nie ganz so hoch, wie es die Breite braeuchte.
    const int hoehe = std::min(height(), width() + 16);
    m_karte->setGeometry(0, (height() - hoehe) / 2, width(), hoehe);
    m_ebene->setGeometry(m_karte->rect());
}

void BakenKarte::paintEvent(QPaintEvent*)
{
    // Was die Karte oben und unten frei laesst, in ihrer eigenen Farbe.
    QPainter p(this);
    p.fillRect(rect(), rolle(Style::kPanelBg));
}

// ── Die Liste ───────────────────────────────────────────────────────

BakenListe::BakenListe(QWidget* parent)
    : QWidget(parent)
{
}

void BakenListe::setStand(const QVector<Bakenansicht::Zeile>& zeilen, int band)
{
    m_zeilen = zeilen;
    m_band = std::clamp(band, 0, Bakenplan::kBaender - 1);
    update();
}

void BakenListe::paintEvent(QPaintEvent*)
{
    m_gezeigt.clear();
    m_fuss.clear();
    m_weitere = 0;

    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const int w = width();
    const bool mitKm = w >= 300;
    const bool mitPeilung = w >= 230;

    const size_t b = static_cast<size_t>(m_band);
    // nachStaerke() ordnet ALLE Zeilen, die Gehoerten zuerst.
    QVector<int> gehoert;
    for (int i : Bakenansicht::nachStaerke(m_zeilen, m_band)) {
        if (m_zeilen[i].band[b].zustand == Zustand::Gehoert) { gehoert << i; }
    }
    QStringList nichts;
    QStringList offen;
    QStringList aus;
    for (const Zeile& z : std::as_const(m_zeilen)) {
        switch (z.band[b].zustand) {
        case Zustand::Nichts: nichts << z.call; break;
        case Zustand::Offen: offen << z.call; break;
        case Zustand::Aus: aus << z.call; break;
        case Zustand::Gehoert: break;
        }
    }

    // Die Zeilen darunter zuerst ausmessen: sie behalten ihren Platz.
    // Solange nichts gemessen ist, waeren achtzehn Namen unter „noch
    // nicht gemessen" nur Laerm.
    const bool nochNichts = gehoert.isEmpty() && nichts.isEmpty();
    auto fussZeile = [this](const QString& titel, const QStringList& namen) {
        if (!namen.isEmpty()) {
            m_fuss << titel + QStringLiteral("  ") + namen.join(QStringLiteral("  "));
        }
    };
    fussZeile(QStringLiteral("Not heard"), nichts);
    if (!nochNichts) { fussZeile(QStringLiteral("Not yet measured"), offen); }
    fussZeile(QStringLiteral("Off air"), aus);

    p.setFont(schrift(p.font(), kSchriftKlein));
    const QFontMetrics fussMass(p.font());
    int fussHoehe = 0;
    QVector<int> hoehen;
    for (const QString& s : std::as_const(m_fuss)) {
        const int h = fussMass.boundingRect(QRect(0, 0, std::max(40, w - 16), 1000),
                                            Qt::TextWordWrap, s).height();
        hoehen << h;
        fussHoehe += h + 6;
    }
    if (fussHoehe > 0) { fussHoehe += 8; }

    const double xRuf = 8;
    const double xBalken = mitKm ? 82 : 70;
    const double xDb = xBalken + 36;
    const double xGrad = xDb + 46;
    const double xKm = xGrad + 42;
    const double xAlter = w - 46;

    const QColor kopf = rolle(Style::kTextScale);
    text(p, {xRuf, 2, 60, 16}, QStringLiteral("Call"), kopf, kSchriftKlein);
    text(p, {xBalken, 2, 34, 16}, QStringLiteral("Power"), kopf, kSchriftKlein);
    text(p, {xDb, 2, 40, 16}, QStringLiteral("S/N"), kopf, kSchriftKlein,
         Qt::AlignRight | Qt::AlignVCenter);
    if (mitPeilung) {
        text(p, {xGrad, 2, 36, 16}, QStringLiteral("Beam"), kopf, kSchriftKlein,
             Qt::AlignRight | Qt::AlignVCenter);
    }
    if (mitKm) {
        text(p, {xKm, 2, 50, 16}, QStringLiteral("km"), kopf, kSchriftKlein,
             Qt::AlignRight | Qt::AlignVCenter);
    }
    int y = kKopfHoehe;
    p.setPen(rolle(Style::kBorder));
    p.drawLine(4, y - 1, w - 4, y - 1);

    // So viele Zeilen, wie ueber dem Fuss Platz haben.
    const int frei = height() - y - fussHoehe - 4;
    int zeigen = std::min<int>(gehoert.size(), std::max(1, frei / kZeilenHoehe));
    if (zeigen < gehoert.size()) {
        // Auch das „+ N weaker" braucht seinen Platz.
        zeigen = std::max(1, (frei - 20) / kZeilenHoehe);
    }

    for (int i = 0; i < zeigen && i < gehoert.size(); ++i) {
        const Zeile& z = m_zeilen[gehoert[i]];
        const Feld& f = z.band[b];
        const double a = deckung(f.alterMs);
        if (f.jetzt) {
            p.setPen(rolle(Style::kGlassSelBorder));
            p.setBrush(rolle(Style::kGlassSelTop));
            p.drawRoundedRect(QRectF(2, y + 1, w - 4, kZeilenHoehe - 2), 3, 3);
        }
        QColor vorne = rolle(Style::kTextPrimary);
        vorne.setAlphaF(a);
        QColor hinten = rolle(Style::kTextSecondary);
        hinten.setAlphaF(a);
        const double yz = y;
        text(p, {xRuf, yz, xBalken - xRuf - 4, kZeilenHoehe}, z.call, vorne, kSchriftWert,
             Qt::AlignLeft | Qt::AlignVCenter, true);
        balken(p, {xBalken, yz + 6.0, 30, 11}, f.striche, bandFarbe(m_band), a);
        text(p, {xDb, yz, 40, kZeilenHoehe},
             QStringLiteral("%1 dB").arg(qRound(f.snrDb)), vorne, kSchriftWert,
             Qt::AlignRight | Qt::AlignVCenter);
        if (mitPeilung && z.peilung >= 0.0) {
            text(p, {xGrad, yz, 36, kZeilenHoehe},
                 QStringLiteral("%1°").arg(qRound(z.peilung) % 360), hinten, kSchriftWert,
                 Qt::AlignRight | Qt::AlignVCenter);
        }
        if (mitKm && z.km >= 0.0) {
            text(p, {xKm, yz, 50, kZeilenHoehe}, QString::number(qRound(z.km)), hinten, kSchriftWert,
                 Qt::AlignRight | Qt::AlignVCenter);
        }
        if (mitKm && xAlter > xKm + 56) {
            text(p, {xAlter, yz, 40, kZeilenHoehe}, alterText(f.alterMs), kopf, kSchriftKlein,
                 Qt::AlignRight | Qt::AlignVCenter);
        }
        m_gezeigt << z.call;
        y += kZeilenHoehe;
    }

    if (gehoert.isEmpty()) {
        const QString band = Bakenplan::bandName(m_band).chopped(1);
        const QString leer = nochNichts
            ? QStringLiteral("Nothing measured on %1 m yet").arg(band)
            : QStringLiteral("No beacon heard on %1 m").arg(band);
        text(p, {8, y + 4.0, w - 16.0, 22}, leer, rolle(Style::kTextSecondary), kSchriftWert);
        y += 30;
    } else if (gehoert.size() > m_gezeigt.size()) {
        m_weitere = static_cast<int>(gehoert.size() - m_gezeigt.size());
        text(p, {8, double(y), w - 16.0, 18},
             QStringLiteral("+ %1 weaker").arg(m_weitere), kopf, kSchriftKlein);
        y += 20;
    }

    y += 8;
    p.setFont(schrift(p.font(), kSchriftKlein));
    p.setPen(kopf);
    for (int i = 0; i < m_fuss.size(); ++i) {
        p.drawText(QRect(8, y, w - 16, hoehen[i]), Qt::TextWordWrap, m_fuss[i]);
        y += hoehen[i] + 6;
    }
}

} // namespace Longpath
