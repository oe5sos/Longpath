// SPDX-License-Identifier: GPL-3.0-or-later
//
// Longpath-eigen. Siehe KiwiHearingDialog.h.
//
//   2026-11-25 — Neu angelegt.

#include "gui/KiwiHearingDialog.h"

#include "core/KiwiGroup.h"
#include "gui/StyleConstants.h"

#include <QDateTime>
#include <QFrame>
#include <QHBoxLayout>
#include <QSet>
#include <QSignalBlocker>
#include <QHeaderView>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QSplitter>
#include <QTableWidget>
#include <QVBoxLayout>

#include <algorithm>

namespace Longpath {

namespace {

QColor col(const char* hex) { return QColor(QLatin1String(hex)); }

QString buttonStyle()
{
    return QStringLiteral(
        "QPushButton { background: %1; color: %2; border: 1px solid %3; "
        "border-radius: 6px; padding: 2px 10px; font-size: 11px; }"
        "QPushButton:hover { background: %4; }"
        "QPushButton:checked { border-color: %5; color: %6; }"
        "QPushButton:disabled { color: %7; }")
        .arg(QLatin1String(Style::kButtonBg), QLatin1String(Style::kTextSecondary),
             QLatin1String(Style::kBorderMuted), QLatin1String(Style::kButtonHover),
             QLatin1String(Style::kBlueBorder), QLatin1String(Style::kTextPrimary),
             QLatin1String(Style::kTextGroupHead));
}

KiwiMapPoint::Heard heardOf(const KiwiHearMeMeter::Result& r)
{
    switch (r.verdict) {
    case KiwiHearMeMeter::Verdict::Hears:
        return KiwiGroup::isWeak(r) ? KiwiMapPoint::Heard::Weak
                                    : KiwiMapPoint::Heard::Hears;
    case KiwiHearMeMeter::Verdict::Nothing: return KiwiMapPoint::Heard::Nothing;
    case KiwiHearMeMeter::Verdict::Unknown: return KiwiMapPoint::Heard::Unknown;
    default:                                return KiwiMapPoint::Heard::None;
    }
}

QColor verdictColor(const KiwiHearMeMeter::Result& r)
{
    switch (r.verdict) {
    case KiwiHearMeMeter::Verdict::Hears:
        return KiwiGroup::isWeak(r) ? col(Style::kAmberWarn) : col(Style::kGreenText);
    case KiwiHearMeMeter::Verdict::Nothing: return col(Style::kTextGroupHead);
    default:                                return col(Style::kTextSecondary);
    }
}

} // namespace

// ── Mini-Wasserfall ─────────────────────────────────────────────────

KiwiMiniWaterfall::KiwiMiniWaterfall(QWidget* parent) : QWidget(parent)
{
    setObjectName(QStringLiteral("kiwiMiniWaterfall"));
}

void KiwiMiniWaterfall::pushRow(const QVector<float>& binsDbm, double lowHz, double highHz,
                                qint64 nowMs)
{
    if (binsDbm.isEmpty() || highHz <= lowHz) { return; }
    if (nowMs < 0) { nowMs = QDateTime::currentMSecsSinceEpoch(); }
    const bool sameRange = !m_pending.bins.isEmpty()
        && m_pending.bins.size() == binsDbm.size()
        && m_pending.lowHz == lowHz && m_pending.highHz == highHz;
    if (!m_pending.bins.isEmpty() && !sameRange) { flushPending(); }
    if (m_pending.bins.isEmpty()) {
        m_pending = {binsDbm, lowHz, highHz};
        m_pendingSinceMs = nowMs;
    } else {
        // Spitzenwert je Punkt: ein kurzer Ruf zwischen zwei Bildzeilen bleibt.
        for (int i = 0; i < binsDbm.size(); ++i) {
            m_pending.bins[i] = std::max(m_pending.bins[i], binsDbm[i]);
        }
    }
    // Die erste Zeile sofort, damit die Kachel nicht leer wartet.
    if (m_rows.isEmpty() || nowMs - m_pendingSinceMs >= m_intervalMs) { flushPending(); }
}

void KiwiMiniWaterfall::flushPending()
{
    if (m_pending.bins.isEmpty()) { return; }
    m_rows.prepend(m_pending);
    if (m_rows.size() > kRows) { m_rows.resize(kRows); }
    m_pending = {};
    update();
}

void KiwiMiniWaterfall::clearRows() { m_rows.clear(); m_pending = {}; update(); }

void KiwiMiniWaterfall::setMarkHz(double hz)
{
    if (hz == m_markHz) { return; }
    m_markHz = hz;
    update();
}

void KiwiMiniWaterfall::render(QImage& img) const
{
    img.fill(col(Style::kInsetBg));
    if (m_rows.isEmpty()) { return; }
    const int W = img.width();
    const int H = img.height();
    // Ausschnitt: +/- kZoomHalfHz um die Marke; ohne Marke im Bereich die
    // ganze Zeile.
    const Row& top = m_rows.first();
    const bool zoom = m_markHz > top.lowHz && m_markHz < top.highHz;
    const double viewLo = zoom ? m_markHz - kZoomHalfHz : top.lowHz;
    const double viewHi = zoom ? m_markHz + kZoomHalfHz : top.highHz;
    for (int y = 0; y < H; ++y) {
        const int r = std::min<int>(int(m_rows.size()) - 1, y * kRows / std::max(1, H));
        if (r >= m_rows.size()) { break; }
        const Row& row = m_rows[r];
        QVector<float> sorted = row.bins;
        std::nth_element(sorted.begin(), sorted.begin() + sorted.size() / 2, sorted.end());
        const float median = sorted[sorted.size() / 2];
        QRgb* line = reinterpret_cast<QRgb*>(img.scanLine(y));
        const double span = row.highHz - row.lowHz;
        for (int x = 0; x < W; ++x) {
            const double hz = viewLo + (double(x) + 0.5) / W * (viewHi - viewLo);
            if (hz < row.lowHz || hz >= row.highHz) { continue; }
            // Zwischen den Punkten weich ueberblenden: gezoomt liegen nur
            // wenige Punkte im Ausschnitt, ohne Ueberblendung wuerden sie als
            // breite Bloecke gezeichnet.
            const int n = int(row.bins.size());
            const double fb = std::clamp((hz - row.lowHz) / span * n - 0.5, 0.0, double(n - 1));
            const int b0 = int(fb);
            const int b1 = std::min(n - 1, b0 + 1);
            const float t = float(fb - b0);
            const float val = row.bins[b0] * (1.0f - t) + row.bins[b1] * t;
            const float v = std::clamp((val - median) / 40.0f, 0.0f, 1.0f);
            const int g = 12 + int(v * 200);
            line[x] = qRgb(g, g, g);
        }
    }
    if (zoom) {
        const int mx = int((m_markHz - viewLo) / (viewHi - viewLo) * W);
        QPainter p(&img);
        p.setPen(QPen(col(Style::kRedBorder), std::max(1, W / 400)));
        p.drawLine(mx, 0, mx, H);
    }
}

QImage KiwiMiniWaterfall::image(int width) const
{
    if (m_rows.isEmpty()) { return {}; }
    QImage img(width, std::max(60, width / 5), QImage::Format_RGB32);
    render(img);
    return img;
}

void KiwiMiniWaterfall::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    QImage img(size(), QImage::Format_RGB32);
    render(img);
    p.drawImage(0, 0, img);
    p.setPen(col(Style::kBorderMuted));
    p.drawRect(rect().adjusted(0, 0, -1, -1));
}

// ── Dialog ───────────────────────────────────────────────────────────

QString KiwiHearingDialog::verdictText(const KiwiHearMeMeter::Result& r)
{
    switch (r.verdict) {
    case KiwiHearMeMeter::Verdict::Waiting:
        return tr("waiting for a transmission");
    case KiwiHearMeMeter::Verdict::Unknown:
        return tr("unknown");
    case KiwiHearMeMeter::Verdict::Hears:
        return KiwiGroup::isWeak(r)
            ? tr("weak  %1").arg(kiwiSUnitsText(r.sUnits, r.overS9Db))
            : tr("hears me  %1").arg(kiwiSUnitsText(r.sUnits, r.overS9Db));
    case KiwiHearMeMeter::Verdict::Nothing:
        return tr("hears nothing");
    }
    return QString();
}

KiwiHearingDialog::KiwiHearingDialog(QWidget* parent) : QDialog(parent)
{
    setObjectName(QStringLiteral("kiwiHearingDialog"));
    setWindowTitle(tr("Where am I heard"));
    resize(760, 620);

    auto* outer = new QVBoxLayout(this);
    auto* top = new QHBoxLayout;
    m_summary = new QLabel(this);
    m_summary->setObjectName(QStringLiteral("kiwiHearingSummary"));
    m_summary->setStyleSheet(QStringLiteral("QLabel { color: %1; font-size: 13px; }")
                                 .arg(QLatin1String(Style::kTextPrimary)));
    top->addWidget(m_summary, 1);
    m_zoom = new QPushButton(tr("Zoom to my Kiwis"), this);
    m_zoom->setCheckable(true);
    m_zoom->setChecked(true);
    m_zoom->setStyleSheet(buttonStyle() + Style::aktivGelb());
    m_add = new QPushButton(tr("Add Kiwi …"), this);
    m_add->setStyleSheet(buttonStyle() + Style::aktivGelb());
    m_add->setObjectName(QStringLiteral("kiwiHearingAdd"));
    top->addWidget(m_zoom);
    top->addWidget(m_add);

    m_pick = new QPushButton(tr("Pick for me"), this);
    m_pick->setObjectName(QStringLiteral("kiwiHearingPick"));
    m_pick->setStyleSheet(buttonStyle());
    m_pick->setToolTip(tr("Chooses the free places from the Kiwis near you on this band."));
    m_restore = new QPushButton(tr("Restore group"), this);
    m_restore->setObjectName(QStringLiteral("kiwiHearingRestore"));
    m_restore->setStyleSheet(buttonStyle());
    m_restore->setVisible(false);
    m_heard = new QPushButton(tr("Heard me"), this);
    m_heard->setObjectName(QStringLiteral("kiwiHearingHeard"));
    m_heard->setStyleSheet(buttonStyle());
    m_heard->setToolTip(tr("Kiwis that have heard you before. Click one to add it again."));
    m_heard->setEnabled(false);
    top->addWidget(m_pick);
    top->addWidget(m_restore);
    top->addWidget(m_heard);
    outer->addLayout(top);

    m_map = new KiwiWorldMap(this);
    m_map->setHeardMode(true);
    m_map->setAutoFit(true);

    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setMinimumHeight(190);
    auto* tilesHost = new QWidget;
    m_tileLayout = new QHBoxLayout(tilesHost);
    m_tileLayout->setContentsMargins(0, 0, 0, 0);
    m_tileLayout->setSpacing(8);
    m_tileLayout->addStretch(1);
    scroll->setWidget(tilesHost);

    m_table = new QTableWidget(0, 6, this);
    m_table->setHorizontalHeaderLabels(
        {tr("Kiwi"), tr("Distance"), tr("Level"), tr("Verdict"), tr("Delay"), tr("Rec")});
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionMode(QAbstractItemView::NoSelection);
    m_table->verticalHeader()->setVisible(false);
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
    m_table->setAccessibleName(tr("Where I am heard, per Kiwi"));

    auto* split = new QSplitter(Qt::Vertical, this);
    split->setChildrenCollapsible(false);
    split->addWidget(m_map);
    split->addWidget(scroll);
    split->addWidget(m_table);
    split->setStretchFactor(0, 4);
    split->setStretchFactor(1, 3);
    split->setStretchFactor(2, 2);
    outer->addWidget(split, 1);

    connect(m_add, &QPushButton::clicked, this, &KiwiHearingDialog::addRequested);
    connect(m_pick, &QPushButton::clicked, this, &KiwiHearingDialog::pickRequested);
    connect(m_restore, &QPushButton::clicked, this, &KiwiHearingDialog::restoreRequested);
    connect(m_zoom, &QPushButton::toggled, m_map, &KiwiWorldMap::setAutoFit);
    connect(m_heard, &QPushButton::clicked, this, [this]() {
        if (m_heardLog.isEmpty()) { return; }
        QMenu menu(this);
        for (const KiwiHeardEntry& e : m_heardLog) {
            QAction* a = menu.addAction(heardEntryText(e));
            a->setData(e.endpoint);
        }
        QAction* chosen = menu.exec(m_heard->mapToGlobal(QPoint(0, m_heard->height())));
        if (chosen) { emit heardKiwiRequested(chosen->data().toString()); }
    });
    // Ein Klick auf einen frueheren Kiwi auf der Karte holt ihn wieder dazu.
    connect(m_map, &KiwiWorldMap::pointClicked, this, [this](const QString& id) {
        if (id.startsWith(QLatin1String("heard:"))) {
            emit heardKiwiRequested(id.mid(6));
        }
    });
    updateSummary({});
}

void KiwiHearingDialog::setRestoreCount(int n)
{
    m_restore->setVisible(n > 0);
    m_restore->setText(tr("Restore group (%1)").arg(n));
}

QString KiwiHearingDialog::heardEntryText(const KiwiHeardEntry& e)
{
    QStringList parts;
    parts << (e.name.isEmpty() ? e.endpoint : e.name);
    if (e.km >= 0.0) { parts << tr("%1 km").arg(qRound(e.km)); }
    parts << kiwiSUnitsText(e.bestSUnits, e.bestOverS9Db);
    if (e.lastFrequencyHz > 0.0) {
        parts << tr("%1 MHz").arg(e.lastFrequencyHz / 1.0e6, 0, 'f', 3);
    }
    parts << e.lastUtc.toUTC().toString(QStringLiteral("dd.MM.yyyy HH:mm 'UTC'"));
    parts << tr("%n time(s)", nullptr, e.count);
    return parts.join(QStringLiteral("  ·  "));
}

void KiwiHearingDialog::setHeardLog(const QVector<KiwiHeardEntry>& entries)
{
    QString sig;
    for (const KiwiHeardEntry& e : entries) {
        sig += e.endpoint + QLatin1Char('|') + QString::number(e.count) + QLatin1Char('|')
             + QString::number(e.bestSUnits) + QLatin1Char('|') + e.name + QLatin1Char(';');
    }
    if (sig == m_heardSignature && !entries.isEmpty()) { return; }
    m_heardSignature = sig;
    m_heardLog = entries;
    m_heard->setEnabled(!entries.isEmpty());
    m_heard->setText(entries.isEmpty() ? tr("Heard me")
                                       : tr("Heard me (%1)").arg(entries.size()));
    rebuildMapAndTable(m_lastRows);
}

void KiwiHearingDialog::setSlotsFree(int free)
{
    m_slotsFree = free;
    m_add->setEnabled(free > 0);
    m_add->setToolTip(free > 0
        ? tr("Open another Kiwi to listen along (%1 of %2 places free).")
              .arg(free).arg(kKiwiMaxTotal)
        : tr("All %1 places are taken. Close one to add another.").arg(kKiwiMaxTotal));
}

void KiwiHearingDialog::setMarkHz(double hz)
{
    m_markHz = hz;
    for (Tile& t : m_tiles) { t.wf->setMarkHz(hz); }
}

void KiwiHearingDialog::setHome(double lat, double lon, bool valid, const QString& label)
{
    m_map->setHome(lat, lon, valid, label);
}

void KiwiHearingDialog::setTransmitting(bool on)
{
    m_transmitting = on;
}

void KiwiHearingDialog::pushWaterfallRow(const QString& id, const QVector<float>& binsDbm,
                                         double lowHz, double highHz, qint64 nowMs)
{
    auto it = m_tiles.find(id);
    if (it == m_tiles.end()) { return; }
    const bool firstRow = it->wf->rowCount() == 0;
    it->wf->pushRow(binsDbm, lowHz, highHz, nowMs);
    if (firstRow) {
        // Das erste Bild ist da: den Hinweis "wartet auf Bild" aus der Kachel nehmen.
        const QString hint = QStringLiteral(" · ") + tr("waiting for picture");
        QString text = it->sub->text();
        if (text.endsWith(hint)) {
            text.chop(hint.size());
            it->sub->setText(text);
        }
    }
}

// Mindestens 196 breit, breiter, wenn die drei Knoepfe es brauchen (auf
// Deutsch "Aufnehmen" / "Schliessen" -- vorher abgeschnitten).
void KiwiHearingDialog::fitTileWidth(Tile& t)
{
    const int knoepfe = t.record->sizeHint().width() + t.play->sizeHint().width()
                        + t.remove->sizeHint().width() + 2 * 4 + 8 + 8 + 2;
    t.frame->setFixedWidth(std::max(196, knoepfe));
}

void KiwiHearingDialog::refitTilesForTest()
{
    for (Tile& t : m_tiles) { fitTileWidth(t); }
}

void KiwiHearingDialog::setWaterfallRowIntervalMs(int ms)
{
    m_rowIntervalMs = ms;
    for (Tile& t : m_tiles) { t.wf->setRowIntervalMs(ms); }
}

void KiwiHearingDialog::clearWaterfall(const QString& id)
{
    auto it = m_tiles.find(id);
    if (it != m_tiles.end()) { it->wf->clearRows(); }
}

QImage KiwiHearingDialog::waterfallImage(const QString& id) const
{
    auto it = m_tiles.constFind(id);
    return it == m_tiles.constEnd() ? QImage() : it->wf->image();
}

QString KiwiHearingDialog::tileVerdictText(const QString& id) const
{
    auto it = m_tiles.constFind(id);
    return it == m_tiles.constEnd() ? QString() : it->verdict->text();
}

QString KiwiHearingDialog::summaryText() const { return m_summary->text(); }

QPushButton* KiwiHearingDialog::recordButtonForTest(const QString& id) const
{
    auto it = m_tiles.constFind(id);
    return it == m_tiles.constEnd() ? nullptr : it->record;
}

QPushButton* KiwiHearingDialog::playButtonForTest(const QString& id) const
{
    auto it = m_tiles.constFind(id);
    return it == m_tiles.constEnd() ? nullptr : it->play;
}

QPushButton* KiwiHearingDialog::removeButtonForTest(const QString& id) const
{
    auto it = m_tiles.constFind(id);
    return it == m_tiles.constEnd() ? nullptr : it->remove;
}

QString KiwiHearingDialog::subTextForTest(const QString& id) const
{
    auto it = m_tiles.constFind(id);
    return it == m_tiles.constEnd() ? QString() : it->sub->text();
}

int KiwiHearingDialog::miniRowsForTest(const QString& id) const
{
    auto it = m_tiles.constFind(id);
    return it == m_tiles.constEnd() ? -1 : it->wf->rowCount();
}

void KiwiHearingDialog::setRows(const QVector<KiwiHearingRow>& rows)
{
    // Alles, was gezeichnet wird, in einer Zeile je Kiwi. Gleicht sie der
    // letzten, ist nichts zu tun: der Takt meldet jede Sekunde neu, und ein
    // ungetreues Neuzeichnen wuerde Auswahl und Scrollen der Tabelle loeschen.
    QStringList parts;
    for (const KiwiHearingRow& r : rows) {
        parts << QStringList{
            r.id, r.name, QString::number(r.km, 'f', 1),
            QString::number(r.lat, 'f', 5), QString::number(r.lon, 'f', 5),
            QString::number(int(r.hasPosition)), r.stateText,
            QString::number(int(r.connected)),
            QString::number(int(r.result.verdict)), QString::number(r.result.rows),
            QString::number(r.result.sUnits), QString::number(r.result.overS9Db),
            QString::number(int(r.result.delayMeasured)),
            QString::number(r.result.delayMs),
            QString::number(int(r.primary)), QString::number(int(r.recording)),
            QString::number(int(r.playable)), QString::number(int(r.playing))}.join(
                QStringLiteral("\x1f"));
    }
    const QString signature = parts.join(QStringLiteral("\x1e"));
    if (signature == m_lastRowsSignature) { return; }
    m_lastRowsSignature = signature;

    // Kacheln abgleichen: neue anlegen, bestehende nachfuehren (damit der
    // Wasserfall nicht jede Sekunde verschwindet), weggefallene entfernen.
    QSet<QString> wanted;
    for (const KiwiHearingRow& r : rows) { wanted.insert(r.id); }
    for (auto it = m_tiles.begin(); it != m_tiles.end();) {
        if (!wanted.contains(it.key())) {
            it->frame->deleteLater();
            it = m_tiles.erase(it);
        } else {
            ++it;
        }
    }
    m_order.clear();
    int position = 0;
    for (const KiwiHearingRow& r : rows) {
        m_order.append(r.id);
        auto it = m_tiles.find(r.id);
        if (it == m_tiles.end()) {
            Tile t;
            t.frame = new QFrame;
            t.frame->setObjectName(QStringLiteral("kiwiHearingTile"));
            t.frame->setFixedWidth(196);
            t.frame->setStyleSheet(QStringLiteral(
                "QFrame#kiwiHearingTile { background: %1; border: 1px solid %2; "
                "border-radius: 6px; }")
                .arg(QLatin1String(Style::kPanelBg), QLatin1String(Style::kBorderMuted)));
            auto* v = new QVBoxLayout(t.frame);
            v->setContentsMargins(8, 6, 8, 6);
            v->setSpacing(4);
            t.name = new QLabel(t.frame);
            t.name->setStyleSheet(QStringLiteral("QLabel { color: %1; font-size: 13px; "
                                                 "font-weight: bold; border: none; }")
                                      .arg(QLatin1String(Style::kTextPrimary)));
            t.sub = new QLabel(t.frame);
            t.sub->setStyleSheet(QStringLiteral("QLabel { color: %1; font-size: 9px; border: none; }")
                                     .arg(QLatin1String(Style::kTextGroupHead)));
            t.wf = new KiwiMiniWaterfall(t.frame);
            t.wf->setMarkHz(m_markHz);
            t.wf->setRowIntervalMs(m_rowIntervalMs);
            t.verdict = new QLabel(t.frame);
            t.verdict->setStyleSheet(QStringLiteral("QLabel { font-size: 13px; border: none; }"));
            auto* buttons = new QHBoxLayout;
            buttons->setSpacing(4);
            t.record = new QPushButton(tr("Record"), t.frame);
            t.record->setCheckable(true);
            t.record->setStyleSheet(buttonStyle() + Style::aktivGelb());
            t.remove = new QPushButton(tr("Close"), t.frame);
            t.remove->setStyleSheet(buttonStyle() + Style::aktivGelb());
            t.play = new QPushButton(tr("Play"), t.frame);
            t.play->setCheckable(true);
            t.play->setStyleSheet(buttonStyle() + Style::aktivGelb());
            // Drei Knoepfe in der Kachel: schmalerer Innenrand, sonst stand
            // "ufnehme" / "chliesse" da (Bild des Betreibers 2026-12-06).
            for (QPushButton* b : {t.record, t.play, t.remove}) {
                b->setStyleSheet(b->styleSheet()
                                 + QStringLiteral("QPushButton { padding: 2px 6px; }"));
            }
            buttons->addWidget(t.record);
            buttons->addWidget(t.play);
            buttons->addWidget(t.remove);
            v->addWidget(t.name);
            v->addWidget(t.sub);
            v->addWidget(t.wf, 1);
            v->addWidget(t.verdict);
            v->addLayout(buttons);
            fitTileWidth(t);
            const QString id = r.id;
            connect(t.record, &QPushButton::toggled, this,
                    [this, id](bool on) { emit recordToggled(id, on); });
            connect(t.play, &QPushButton::toggled, this,
                    [this, id](bool on) { emit playToggled(id, on); });
            connect(t.remove, &QPushButton::clicked, this,
                    [this, id]() { emit removeRequested(id); });
            it = m_tiles.insert(r.id, t);
        }
        Tile& t = *it;
        m_tileLayout->insertWidget(position++, t.frame);
        t.name->setText(r.name);
        t.name->setToolTip(r.name);
        QStringList sub;
        if (r.km >= 0.0) { sub << tr("%1 km").arg(qRound(r.km)); }
        sub << r.stateText;
        if (r.playing) {
            // Wiedergabe: Stand und Laenge, mm:ss (Betreiber 2026-12-08: Fortschritt).
            const auto mmss = [](qint64 ms) {
                const qint64 s = qMax<qint64>(0, ms) / 1000;
                return QStringLiteral("%1:%2")
                    .arg(s / 60).arg(s % 60, 2, 10, QLatin1Char('0'));
            };
            sub << tr("playing %1 / %2").arg(mmss(r.playPosMs), mmss(r.playDurMs));
        }
        if (r.result.delayMs > 0) {
            sub << tr("delay %1 s").arg(r.result.delayMs / 1000.0, 0, 'f', 1);
        }
        // Verbunden, aber noch kein Bild: sonst bleibt die Kachel leer, ohne Grund
        // (Betreiber 2026-12-07). Sobald eine Zeile da ist, verschwindet der Hinweis.
        if (r.connected && t.wf->rowCount() == 0) {
            sub << tr("waiting for picture");
        }
        t.sub->setText(sub.join(QStringLiteral(" · ")));
        t.verdict->setText(verdictText(r.result));
        t.verdict->setStyleSheet(QStringLiteral("QLabel { color: %1; font-size: 13px; border: none; }")
                                     .arg(verdictColor(r.result).name()));
        {
            const QSignalBlocker b(t.record);
            t.record->setChecked(r.recording);
        }
        // Abspielen nur, wenn eine fertige Aufnahme da ist und nicht gerade
        // mitgeschnitten wird.
        t.play->setEnabled(r.playable && !r.recording);
        t.play->setToolTip(r.recording ? tr("Stop the recording first.")
                                       : tr("Play the last recording. Everything else goes quiet."));
        {
            const QSignalBlocker b(t.play);
            t.play->setChecked(r.playing);
        }
        // Auch der Kiwi von "Mein Signal" laesst sich schliessen (Betreiber
        // 2026-12-06: "auch wenn kein Signal ankommt ... mit X schliessen",
        // bei "wartet auf eine Sendung" fehlte der Knopf).
        t.remove->setVisible(true);
        t.remove->setToolTip(tr("Disconnect this Kiwi."));
    }
    m_lastRows = rows;
    rebuildMapAndTable(rows);
    updateSummary(rows);
}

void KiwiHearingDialog::rebuildMapAndTable(const QVector<KiwiHearingRow>& rows)
{
    QVector<KiwiMapPoint> points;
    for (const KiwiHearingRow& r : rows) {
        if (!r.hasPosition) { continue; }
        KiwiMapPoint p;
        p.id = r.id;
        p.name = r.name.left(14);
        p.lat = r.lat;
        p.lon = r.lon;
        p.state = r.connected ? KiwiMapPoint::State::Free : KiwiMapPoint::State::Offline;
        p.heard = heardOf(r.result);
        p.open = true;
        if (r.result.verdict == KiwiHearMeMeter::Verdict::Hears) {
            p.label = kiwiSUnitsText(r.result.sUnits, r.result.overS9Db);
        }
        p.detail = QStringLiteral("%1\n%2").arg(r.name, verdictText(r.result));
        points.append(p);
    }
    // Fruehere Hoerer, die gerade nicht offen sind: Punkt ohne Linie.
    QSet<QString> offen;
    for (const KiwiHearingRow& r : rows) { offen.insert(r.name); }
    for (const KiwiHeardEntry& e : m_heardLog) {
        if (!e.hasPosition || offen.contains(e.name)) { continue; }
        KiwiMapPoint p;
        p.id = QStringLiteral("heard:") + e.endpoint;
        p.name = (e.name.isEmpty() ? e.endpoint : e.name).left(14);
        p.lat = e.lat;
        p.lon = e.lon;
        p.state = KiwiMapPoint::State::Offline;
        p.heard = KiwiMapPoint::Heard::Hears;
        p.open = false;
        p.detail = tr("Heard you before\n%1").arg(heardEntryText(e));
        points.append(p);
    }
    m_map->setPoints(points);

    m_table->setRowCount(rows.size());
    for (int i = 0; i < rows.size(); ++i) {
        const KiwiHearingRow& r = rows[i];
        const auto cell = [this, i](int c, const QString& s, const QColor& color = QColor()) {
            auto* item = new QTableWidgetItem(s);
            if (color.isValid()) { item->setForeground(color); }
            m_table->setItem(i, c, item);
        };
        cell(0, r.name);
        cell(1, r.km >= 0 ? tr("%1 km").arg(qRound(r.km)) : QString());
        cell(2, r.result.verdict == KiwiHearMeMeter::Verdict::Hears
                    ? kiwiSUnitsText(r.result.sUnits, r.result.overS9Db) : QStringLiteral("—"));
        cell(3, verdictText(r.result), verdictColor(r.result));
        cell(4, r.result.delayMs > 0
                    ? tr("%1 s").arg(r.result.delayMs / 1000.0, 0, 'f', 1) : QString());
        cell(5, r.recording ? QStringLiteral("●") : QString());
    }
}

void KiwiHearingDialog::updateSummary(const QVector<KiwiHearingRow>& rows)
{
    QVector<KiwiHearMeMeter::Result> results;
    QVector<double> kms;
    QStringList names;
    for (const KiwiHearingRow& r : rows) {
        results.append(r.result);
        kms.append(r.km);
        names.append(r.name);
    }
    const KiwiGroup::Summary s = KiwiGroup::summarize(results, kms);
    if (rows.isEmpty()) {
        m_summary->setText(tr("No Kiwi listening along yet — add one."));
    } else if (s.judged == 0) {
        m_summary->setText(tr("%1 Kiwis listening along. Transmit to see who hears you.")
                               .arg(rows.size()));
    } else {
        QString text = tr("%1 of %2 hear me").arg(s.hears).arg(s.judged);
        if (s.farthestKm >= 0.0) {
            text += tr(" · farthest: %1 km").arg(qRound(s.farthestKm));
        }
        m_summary->setText(text);
    }
}

} // namespace Longpath
