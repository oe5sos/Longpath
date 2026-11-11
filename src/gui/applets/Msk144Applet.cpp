// =================================================================
// src/gui/applets/Msk144Applet.cpp  (Longpath)
// =================================================================
//
// Warum hier nicht je Periode geräumt wird, und dass die Gestaltung
// noch aussteht: siehe Kopf von Msk144Applet.h.
//
// =================================================================
// Modification history (Longpath):
//   2026-11-05 — Original for Longpath by Martin Fischer (OE5SOS),
//                 AI-assisted via Anthropic Claude (Claude Code).
// =================================================================

#include "Msk144Applet.h"

#include "core/AppSettings.h"
#include "core/AudioEngine.h"
#include "core/Msk144Pack77.h"
#include "core/audio/AudioTapRing.h"
#include "gui/StyleConstants.h"
#include "models/RadioModel.h"
#include "models/SliceModel.h"

#include "msk144_ldpc.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QPainter>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>

#include <vector>

namespace Longpath {

namespace {

/// Wie beim CW-Applet: eine Sekunde Stereo bei 48 kHz.
constexpr int kTapRingFloats = 48000;

/// Alle 50 ms nachschauen. Ein MSK144-Block ist 597 ms lang; die
/// Pumpe muss nur deutlich schneller sein als das, damit der Ring
/// nicht überläuft.
constexpr int kPumpIntervalMs = 50;

/// Wie viele Zeilen stehen bleiben. MSK144 kann an einem guten
/// Abend hunderte bringen; irgendwann muss es eine Grenze geben,
/// damit ein Dauerlauf nicht wächst.
constexpr int kMaxZeilen = 500;

enum Spalte {
    SpalteZeit = 0,
    SpalteDb,
    SpalteDt,
    SpalteDauer,
    SpalteFreq,
    SpalteNachricht,
    SpalteAnzahl
};

/// Die Periode, über die der Streifen zeichnet.
constexpr double kPeriodeSek = 15.0;

/// Ein Rahmen (864 Proben bei 12 kHz). Kürzer kann ein Burst nicht
/// sein, der eine Nachricht trägt — darum die kleinste Marke.
constexpr double kRahmenMs = 72.0;

} // namespace

/// ── Entwurf C: der Burst-Streifen ─────────────────────────────────
///
/// Ein schmaler Balken über der Liste: wo in den 15 s lagen die
/// Bursts, und wie lang waren sie.
///
/// **Warum er die Arbeit wert ist.** Bei Meteorscatter ist die Lage
/// im Fenster die halbe Information. Zwei Bursts dicht beieinander
/// heißen „die Spur hält" — einer allein heißt „das war's". In der
/// DT-Spalte sieht man das erst beim Rechnen, hier auf einen Blick.
///
/// Hausstil: der Streifen ist die EINZIGE Stelle im Applet mit
/// Farbe, und er bedeckt weit unter einem Prozent der Fläche.
class Msk144Applet::BurstStreifen : public QWidget
{
public:
    explicit BurstStreifen(QWidget* eltern = nullptr) : QWidget(eltern)
    {
        setMinimumHeight(20);
        setMaximumHeight(20);
    }

    void leeren()
    {
        m_bursts.clear();
        update();
    }

    /// `dauerMs` 0 heißt „noch nicht bekannt" — dann wird ein Rahmen
    /// breit gezeichnet, nicht nichts. Ein Burst, den der Dekoder
    /// gelesen hat, war mindestens so lang.
    void hinzu(double tSekunden, double dauerMs)
    {
        m_bursts.append(qMakePair(tSekunden, qMax(dauerMs, kRahmenMs)));
        update();
    }

    /// Die jetzt bekannte Dauer nachtragen — die zweite Meldung
    /// desselben Bursts.
    void dauerNachtragen(double tSekunden, double dauerMs)
    {
        for (int i = m_bursts.size() - 1; i >= 0; --i) {
            if (qAbs(m_bursts[i].first - tSekunden) < 0.05) {
                m_bursts[i].second = qMax(dauerMs, kRahmenMs);
                update();
                return;
            }
        }
        hinzu(tSekunden, dauerMs);
    }

    int anzahlFuerTest() const { return int(m_bursts.size()); }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        const QRect r = rect().adjusted(0, 0, -1, -1);
        p.fillRect(r, QColor(Style::kInsetBg));
        p.setPen(QColor(Style::kInsetBorder));
        p.setBrush(Qt::NoBrush);
        p.drawRect(r);

        p.setPen(QColor(Style::kTextTertiary));
        QFont f = font();
        f.setPixelSize(8);
        p.setFont(f);
        p.drawText(r.adjusted(4, 0, 0, -1), Qt::AlignLeft | Qt::AlignBottom,
                   QStringLiteral("0 s"));
        p.drawText(r.adjusted(0, 0, -4, -1), Qt::AlignRight | Qt::AlignBottom,
                   QStringLiteral("15 s"));

        p.setPen(Qt::NoPen);
        p.setBrush(QColor(Style::kAccent));
        for (const auto& b : m_bursts) {
            const double anteil = qBound(0.0, b.first / kPeriodeSek, 1.0);
            const int x = r.left() + 4 + int((r.width() - 8) * anteil);
            const int w = qMax(2, int((r.width() - 8)
                                      * (b.second / 1000.0) / kPeriodeSek));
            p.drawRect(QRect(x, r.top() + 5, w, 9));
        }
    }

private:
    QVector<QPair<double, double>> m_bursts;   ///< Sekunde, Dauer in ms
};

QWidget* Msk144Applet::stripForTest() const { return m_streifen; }

Msk144Applet::Msk144Applet(RadioModel* model, QWidget* parent)
    : AppletWidget(model, parent)
{
    // Die Kette: Pack-Schicht (ft8_lib) -> LDPC -> Dekoder -> Takt.
    m_pack = std::make_unique<Msk144Pack77>();
    m_ldpc = std::make_unique<::Msk144Ldpc>(true);   // true = dekodieren
    m_ldpc->setzePack(m_pack.get());

    m_decoder = std::make_unique<::Msk144Decoder>();
    m_decoder->setzeNachrichten(m_ldpc.get());

    m_strom = new Msk144Stream(this);
    m_strom->setzeDekoder(m_decoder.get());

    connect(m_strom, &Msk144Stream::zeileGefunden,
            this, &Msk144Applet::onZeile);
    connect(m_strom, &Msk144Stream::periodeVorbei,
            this, &Msk144Applet::onPeriodeVorbei);

    buildUI();

    // Die gemerkte Entzerrerstufe anwenden — sonst stünde sie im
    // Zahnrad richtig und wäre im Dekoder trotzdem aus.
    setzeEntzerrer(AppSettings::instance()
                       .value(QStringLiteral("Msk144/Entzerrer"),
                              QStringLiteral("0"))
                       .toString()
                       .toInt());

    m_tapRing = std::make_unique<AudioTapRing>(kTapRingFloats);

    m_pumpTimer = new QTimer(this);
    m_pumpTimer->setInterval(kPumpIntervalMs);
    connect(m_pumpTimer, &QTimer::timeout, this, [this]() {
        if (!m_tapRing || !m_strom) { return; }
        static thread_local std::vector<float> scratch;
        const int want = kTapRingFloats / 4;   // ~125 ms stereo
        if (int(scratch.size()) < want) { scratch.resize(size_t(want)); }
        const int got = m_tapRing->read(scratch.data(), want);
        if (got >= 2) {
            m_strom->feedAudio(scratch.data(), got / 2);
        }
    });
    m_pumpTimer->start();
}

Msk144Applet::~Msk144Applet()
{
    // Reihenfolge wie beim CW- und RTTY-Applet: erst die Pumpe, dann
    // der Abgriff, dann das Rechnende. Umgekehrt greift der Tonfaden
    // in einen Ring, den es nicht mehr gibt -- und das stürzt beim
    // Beenden ab, nicht im Betrieb (siehe
    // longpath-abbau-absturz-klasse).
    if (m_pumpTimer) { m_pumpTimer->stop(); }
    if (m_model && m_model->audioEngine()) {
        m_model->audioEngine()->setMsk144Tap(nullptr, -1);
    }
    if (m_strom) { m_strom->setzeDekoder(nullptr); }
}

void Msk144Applet::buildUI()
{
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(8, 8, 8, 8);
    root->setSpacing(6);

    // -- Zeile 1: Status ---------------------------------------------------
    auto* statusRow = new QHBoxLayout();
    m_status = new QLabel(tr("waiting"), this);
    m_status->setStyleSheet(QStringLiteral("QLabel { color: %1; font-size: 10px; }")
                                .arg(Style::kTextSecondary));
    statusRow->addWidget(m_status);
    statusRow->addStretch(1);
    root->addLayout(statusRow);

    // -- Zeile 2: der Burst-Streifen (Entwurf C) ---------------------------
    m_streifen = new BurstStreifen(this);
    root->addWidget(m_streifen);

    // -- Zeile 3: die Tabelle ----------------------------------------------
    //
    // Die Spalten sind die, die WSJT-X für MSK144 zeigt: Zeit, dB,
    // DT, Frequenz, Nachricht. `feedback-n1mm-dxlog-als-massstab`
    // gilt fürs Logprogramm; für die Betriebsart ist WSJT-X der
    // Maßstab, weil die Gegenstation es benutzt.
    m_tabelle = new QTableWidget(0, SpalteAnzahl, this);
    m_tabelle->setHorizontalHeaderLabels(
        {tr("UTC"), tr("dB"), tr("DT"), tr("ms"), tr("Hz"), tr("Message")});
    m_tabelle->verticalHeader()->setVisible(false);
    m_tabelle->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_tabelle->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_tabelle->setFont(Style::monoFont(font(), 11));
    m_tabelle->setMinimumHeight(120);
    // ── Spaltenbreiten, gemessen statt geraten ────────────────────
    //
    // Der Entwurf auf dem Blatt hatte sechs Spalten mühelos
    // nebeneinander. Im gebauten Widget bei 340 px fielen Hz und
    // Nachricht heraus und ein Rollbalken fraß eine Zeile — die
    // Vorgabebreiten von QTableWidget sind rund 100 px je Spalte.
    //
    // Darum fest: fünf schmale Spalten, die Nachricht nimmt den
    // Rest. Zusammen 186 px, bei 340 bleiben rund 150 für den Text
    // — genug für „OE5SOS DL7ABC R+03".
    // Breiten am gebauten Widget gemessen, nicht am Entwurfsblatt:
    // bei 11 px Schreibmaschinenschrift ist eine Ziffer rund 6,6 px.
    // Vier Ziffern („12.6", „1100", „1498") brauchen also 36 — mit
    // 30 bzw. 32 stand dort „12…" und „11…".
    //   UTC 6 Zeichen · dB 3 · DT 4 · ms 4 · Hz 4 · Nachricht Rest
    static const int kBreiten[SpalteAnzahl] = {46, 26, 36, 36, 36, 0};
    for (int c = 0; c < SpalteAnzahl; ++c) {
        if (c == SpalteNachricht) {
            m_tabelle->horizontalHeader()->setSectionResizeMode(
                c, QHeaderView::Stretch);
        } else {
            m_tabelle->horizontalHeader()->setSectionResizeMode(
                c, QHeaderView::Fixed);
            m_tabelle->setColumnWidth(c, kBreiten[c]);
        }
    }
    // Kein waagrechter Rollbalken: er nähme eine Zeile weg, und
    // wegrollen soll man hier nichts müssen.
    m_tabelle->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_tabelle->verticalHeader()->setDefaultSectionSize(16);
    m_tabelle->setShowGrid(false);
    // Kopfzeilen linksbündig wie die Werte darunter.
    m_tabelle->horizontalHeader()->setDefaultAlignment(
        Qt::AlignLeft | Qt::AlignVCenter);
    m_tabelle->setStyleSheet(QStringLiteral(
        "QTableWidget { background: %1; color: %2; border: 1px solid %3; }"
        "QHeaderView::section { background: %1; color: %4;"
        " border: 0px; border-bottom: 1px solid %3; padding: 1px 2px;"
        " font-size: 9px; }")
        .arg(Style::kInsetBg, Style::kTextPrimary, Style::kInsetBorder,
             Style::kTextTertiary));
    root->addWidget(m_tabelle);

    // -- Zeile 4: Knöpfe ---------------------------------------------------
    auto* ctrlRow = new QHBoxLayout();
    ctrlRow->addStretch(1);
    m_leerenBtn = styledButton(QStringLiteral("Leeren"), 60);
    connect(m_leerenBtn, &QPushButton::clicked, this, [this]() {
        m_tabelle->setRowCount(0);
        if (m_streifen) { m_streifen->leeren(); }
    });
    ctrlRow->addWidget(m_leerenBtn);
    root->addLayout(ctrlRow);
}

void Msk144Applet::setSlice(SliceModel* slice)
{
    if (m_slice == slice) { return; }
    m_slice = slice;
    updateAudioTap();
}

void Msk144Applet::updateAudioTap()
{
    if (!m_model || !m_model->audioEngine() || !m_tapRing) { return; }
    if (m_slice) {
        m_model->audioEngine()->setMsk144Tap(m_tapRing.get(),
                                             m_slice->sliceIndex());
    } else {
        m_model->audioEngine()->setMsk144Tap(nullptr, -1);
    }
}

bool Msk144Applet::hasExtendedSettings() const { return true; }

void Msk144Applet::openExtendedSettings()
{
    // Dasselbe Muster wie beim CW-Applet: ein frisches Blatt bei
    // jedem Öffnen, `Qt::Popup` schließt beim Klick daneben.
    auto* popup = new QWidget(this, Qt::Popup);
    popup->setAttribute(Qt::WA_DeleteOnClose);
    popup->setStyleSheet(QStringLiteral(
        "QWidget { background: %1; border: 1px solid %2; }")
        .arg(Style::kPanelBg, Style::kBorder));
    auto* vbox = new QVBoxLayout(popup);
    vbox->setContentsMargins(10, 10, 10, 10);
    vbox->setSpacing(6);
    vbox->addWidget(receiverChoiceWidget(popup));

    // ── Der Entzerrer ──────────────────────────────────────────────
    //
    // Er trainiert von selbst, sobald eine starke Zeile von der
    // gearbeiteten Station kommt (über 5 dB, wenige Bitfehler, ein
    // Rahmen Abstand). ANGEWENDET wird er aber nur, was hier
    // eingeschaltet ist — ohne diesen Schalter wäre
    // `SetMsk144RxEqual` unerreichbar, und das Training liefe für
    // nichts.
    //
    // Die vier Stufen sind MSHVs eigene (`msk144_decode.cpp:2227`):
    // `s` ist die Stärke, `d` die Verzerrung über der Frequenz.
    auto* titel = new QLabel(tr("Equaliser"), popup);
    titel->setStyleSheet(QStringLiteral("QLabel { color: %1; font-size: 10px;"
                                        " border: 0; }")
                             .arg(Style::kTextSecondary));
    vbox->addWidget(titel);

    auto* wahl = new QComboBox(popup);
    wahl->addItem(tr("off"), 0);
    wahl->addItem(tr("amplitude (s)"), 1);
    wahl->addItem(tr("phase (d)"), 2);
    wahl->addItem(tr("both"), 3);
    wahl->setCurrentIndex(m_entzerrer);
    connect(wahl, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int i) { setzeEntzerrer(i); });
    vbox->addWidget(wahl);

    auto* hinweis = new QLabel(
        tr("Trains on the worked station, not on CQ."), popup);
    hinweis->setStyleSheet(QStringLiteral("QLabel { color: %1;"
                                          " font-size: 9px; border: 0; }")
                               .arg(Style::kTextTertiary));
    hinweis->setWordWrap(true);
    vbox->addWidget(hinweis);

    popup->adjustSize();
    popup->move(mapToGlobal(QPoint(width() - popup->width() - 8, 24)));
    popup->show();
}

void Msk144Applet::setzeEntzerrer(int stufe)
{
    m_entzerrer = qBound(0, stufe, 3);
    if (m_decoder) { m_decoder->SetMsk144RxEqual(m_entzerrer); }
    AppSettings::instance().setValue(QStringLiteral("Msk144/Entzerrer"),
                                     QString::number(m_entzerrer));
}

void Msk144Applet::syncFromModel()
{
    setSlice(boundSlice());
}

int Msk144Applet::zeilenImFenster() const
{
    return m_tabelle ? m_tabelle->rowCount() : 0;
}

int Msk144Applet::zeileSuchen(const Msk144Decode& zeile) const
{
    if (!m_tabelle) { return -1; }
    // Von hinten: die zweite Meldung kommt kurz nach der ersten.
    for (int r = m_tabelle->rowCount() - 1; r >= 0; --r) {
        QTableWidgetItem* msg = m_tabelle->item(r, SpalteNachricht);
        QTableWidgetItem* dt = m_tabelle->item(r, SpalteDt);
        if (msg == nullptr || dt == nullptr) { continue; }
        if (msg->text() != zeile.text) { continue; }
        // Die Zeit in der Periode ist auf eine Dezimale gemeldet;
        // dieselbe Zeile trägt denselben Wert.
        if (qAbs(dt->text().replace(QLatin1Char(','), QLatin1Char('.'))
                     .toDouble() - zeile.tSekunden) < 0.05) {
            return r;
        }
    }
    return -1;
}

void Msk144Applet::onZeile(const Msk144Decode& zeile,
                           const QDateTime& periodenBeginn)
{
    if (!m_tabelle) { return; }

    // ── Dieselbe Zeile kommt ZWEIMAL ───────────────────────────────
    //
    // Der Dekoder meldet zuerst, sobald er die Nachricht gelesen
    // hat, und noch einmal mit Dauer und MS-Rapport, wenn der Burst
    // vorbei ist (`msk144_decode.cpp:2650`). Die zweite Meldung
    // ERGÄNZT die erste, sie ist kein neuer Burst — sonst stünde
    // jeder doppelt im Fenster.
    const int vorhanden = zeileSuchen(zeile);

    // ── Und sonst: nicht räumen, anhängen ──────────────────────────
    //
    // Das ist der Unterschied zum FT8-Applet. Ein Burst, der um
    // 20:14:03,4 kam, ist nicht weniger wert, weil um 20:14:15 die
    // Periode zu Ende war. Siehe Kopf.
    const int r = (vorhanden >= 0) ? vorhanden : m_tabelle->rowCount();
    if (vorhanden < 0) { m_tabelle->insertRow(r); }

    // Die Zeit ist Periodenbeginn plus die Lage im Fenster -- bei
    // Meteorscatter ist genau diese Lage die halbe Information.
    const QDateTime wann =
        periodenBeginn.addMSecs(qint64(zeile.tSekunden * 1000.0));

    auto setze = [this, r](int spalte, const QString& text) {
        auto* item = new QTableWidgetItem(text);
        m_tabelle->setItem(r, spalte, item);
    };
    setze(SpalteZeit, wann.toString(QStringLiteral("hhmmss")));
    setze(SpalteDb, QString::number(zeile.snrDb));
    setze(SpalteDt, QString::number(zeile.tSekunden, 'f', 1));
    // Leer, solange der Burst läuft — nicht „0".
    setze(SpalteDauer, zeile.dauerMs > 0.0
                           ? QString::number(int(zeile.dauerMs))
                           : QString());
    setze(SpalteFreq, QString::number(zeile.freqHz, 'f', 0));
    setze(SpalteNachricht, zeile.text);

    if (m_streifen) {
        if (vorhanden >= 0) {
            m_streifen->dauerNachtragen(zeile.tSekunden, zeile.dauerMs);
        } else {
            m_streifen->hinzu(zeile.tSekunden, zeile.dauerMs);
        }
    }

    while (m_tabelle->rowCount() > kMaxZeilen) {
        m_tabelle->removeRow(0);
    }
    m_tabelle->scrollToBottom();

    m_periodenOhneFund = 0;
    if (m_status) {
        // Der MS-Rapport steht vorn, wenn er da ist: das ist die
        // Zahl, die im Meteorscatter-Betrieb ausgetauscht wird.
        const QString rapport = zeile.msRapport.isEmpty()
                                    ? QString()
                                    : zeile.msRapport + QStringLiteral("  ");
        m_status->setText(tr("%1%2  %3 dB  %4 Hz")
                              .arg(rapport)
                              .arg(zeile.text)
                              .arg(zeile.snrDb)
                              .arg(zeile.freqHz, 0, 'f', 0));
    }
}

void Msk144Applet::onPeriodeVorbei(const QDateTime& periodenBeginn, int funde)
{
    Q_UNUSED(periodenBeginn)
    if (!m_status) { return; }

    if (funde > 0) {
        m_periodenOhneFund = 0;
        return;
    }

    // Eine stille Periode wird gezählt und angezeigt. Das ist nicht
    // Zierde: ein toter Dekoder und ein stilles Band sehen sonst
    // gleich aus, und genau diese Verwechslung hat bei FT8 schon
    // Stunden gekostet (siehe Ft8Stream.h).
    ++m_periodenOhneFund;
    m_status->setText(tr("%n quiet period(s)", "", m_periodenOhneFund));

    // Der Streifen zeigt DIESE Periode, nicht den Abend — sonst
    // wäre er nach einer Stunde ein durchgehender Balken. Die Liste
    // bleibt stehen, der Streifen fängt neu an.
    if (m_streifen) { m_streifen->leeren(); }
}

} // namespace Longpath
