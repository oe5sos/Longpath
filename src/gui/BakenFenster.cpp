// SPDX-License-Identifier: GPL-3.0-or-later
// no-port-check: Longpath-eigen, siehe BakenFenster.h.
//
// =================================================================
// src/gui/BakenFenster.cpp  (Longpath)
// =================================================================
// Modification history (Longpath):
//   2026-12-08 -- Neu. Martin Fischer (OE5SOS), AI-assisted via
//                 Anthropic Claude (Claude Code).
// =================================================================

#include "gui/BakenFenster.h"

#include "core/AppSettings.h"
#include "core/BakenAnsicht.h"
#include "core/BakenEmpfangZweit.h"
#include "core/BakenStatus.h"
#include "core/Bakenplan.h"
#include "gui/StyleConstants.h"
#include "gui/widgets/BakenAnzeige.h"
#include "models/BakenEmpfangAktiv.h"
#include "models/BakenZugang.h"
#include "models/RadioModel.h"
#include "models/SliceModel.h"

#include <QCloseEvent>
#include <QDateTime>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>

namespace Longpath {

namespace {

constexpr int kListeBreit = 360;
const char* const kLageSchluessel = "BakenFensterGeometry";
const char* const kBandSchluessel = "BakenBand";

enum BandStil { Frei = 0, Gewaehlt = 1, Laeuft = 2 };

QString pillenStil(BandStil stil)
{
    // Auto laeuft: das Band, auf dem gerade gehoert wird, liegt als Mulde
    // da; die gelbe Pille bleibt der Wahl des Betreibers.
    const QString grund = stil == Laeuft
        ? Style::buttonBaseStyle() + Style::muldeStyle(QStringLiteral("QPushButton"))
        : Style::buttonBaseStyle() + Style::aktivGelb();
    return grund + QStringLiteral("QPushButton { padding: 2px 6px; }");
}

QPushButton* pille(const QString& text, int breite, QWidget* eltern)
{
    auto* b = new QPushButton(text, eltern);
    b->setCheckable(true);
    // Eingabe in einem Dialog drueckt sonst die erste Pille.
    b->setAutoDefault(false);
    b->setFocusPolicy(Qt::NoFocus);
    b->setStyleSheet(pillenStil(Frei));
    b->setFixedSize(breite, 24);
    return b;
}

// Schriftgroessen nur von der Leiter (verify-style-drift.py).
QLabel* wort(const char* farbe, QWidget* eltern)
{
    auto* l = new QLabel(eltern);
    l->setStyleSheet(QStringLiteral("QLabel { color: %1; font-size: 13px;"
                                    " background: transparent; }")
                         .arg(Style::hexRole(farbe)));
    return l;
}

QString bandKurz(int band)
{
    return Bakenplan::bandName(band).chopped(1);   // „20m" -> „20"
}

} // namespace

BakenFenster::BakenFenster(RadioModel* model, QWidget* parent)
    : QDialog(parent), m_model(model)
{
    setWindowTitle(QStringLiteral("Beacon Monitor"));
    setObjectName(QStringLiteral("bakenFenster"));

    m_fabrik = [this]() -> std::unique_ptr<BakenEmpfang> {
        if (m_model && m_model->istFlexVerbunden()) {
            return std::make_unique<BakenEmpfangZweit>(bakenZweitZugang(m_model));
        }
        return std::make_unique<BakenEmpfangAktiv>(bakenAktivZugang(m_model));
    };

    m_status = new BakenStatus({}, this);
    m_takt = new QTimer(this);
    m_takt->setInterval(500);

    bool ok = false;
    const int gemerkt = AppSettings::instance()
                            .value(QLatin1String(kBandSchluessel), -1)
                            .toInt(&ok);
    m_monitor.setBandWahl(ok ? gemerkt : Bakenmonitor::kReihum);
    if (m_monitor.bandWahl() >= 0) { m_letztesBand = m_monitor.bandWahl(); }

    baue();

    connect(m_takt, &QTimer::timeout, this, &BakenFenster::aktualisiere);
    connect(m_status, &BakenStatus::geaendert, this, &BakenFenster::aktualisiere);
    connect(&m_monitor, &Bakenmonitor::zustandGeaendert, this, &BakenFenster::aktualisiere);
    connect(&m_monitor, &Bakenmonitor::abgestimmt, this, [this](int band) {
        m_letztesBand = band;
        aktualisiere();
    });
    connect(&m_monitor, &Bakenmonitor::gemessen, this, &BakenFenster::aktualisiere);
    connect(&m_monitor, &Bakenmonitor::abgebrochen, this, [this](const QString& grund) {
        zeigeMeldung(QStringLiteral("Stopped: %1").arg(grund));
        aktualisiere();
    });

    setMinimumSize(340, 540);
    resize(940, 640);
    const QByteArray lage = AppSettings::instance()
                                .value(QLatin1String(kLageSchluessel))
                                .toByteArray();
    if (!lage.isEmpty()) { restoreGeometry(lage); }
    ordne(width() >= kBreitAb);
    aktualisiere();
}

BakenFenster::~BakenFenster()
{
    // Beim Abbau soll nichts mehr in halb zerlegte Widgets zeichnen.
    m_monitor.disconnect(this);
    m_monitor.stoppe();
}

void BakenFenster::baue()
{
    auto* aussen = new QVBoxLayout(this);
    aussen->setContentsMargins(6, 6, 6, 6);
    aussen->setSpacing(5);

    m_start = pille(QStringLiteral("Start"), 56, this);
    m_start->setObjectName(QStringLiteral("bakenStart"));
    connect(m_start, &QPushButton::clicked, this, &BakenFenster::umschalten);

    m_bandReihe = new QWidget(this);
    auto* reihe = new QHBoxLayout(m_bandReihe);
    reihe->setContentsMargins(0, 0, 0, 0);
    reihe->setSpacing(3);
    for (int i = 0; i <= Bakenplan::kBaender; ++i) {
        auto* b = pille(i == 0 ? QStringLiteral("Auto") : bandKurz(i - 1),
                        i == 0 ? 46 : 34, m_bandReihe);
        b->setObjectName(QStringLiteral("bakenBand%1").arg(i));
        b->setToolTip(i == 0
            ? QStringLiteral("Step through all five bands, three minutes each")
            : QStringLiteral("Stay on %1 m").arg(bandKurz(i - 1)));
        connect(b, &QPushButton::clicked, this, [this, i]() {
            waehleBand(i == 0 ? Bakenmonitor::kReihum : i - 1);
        });
        reihe->addWidget(b);
        m_baender << b;
        m_bandStil << Frei;
    }

    m_stand = wort(Style::kTextPrimary, this);
    // Der Text wechselt im Sekundentakt und darf nie die Breite bestimmen.
    m_stand->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_empfaenger = wort(Style::kTextSecondary, this);

    m_zeile1 = new QHBoxLayout;
    m_zeile1->setSpacing(8);
    m_zeile1->addWidget(m_start);
    m_zeile1->addWidget(m_stand, 1);
    m_zeile1->addWidget(m_empfaenger);
    aussen->addLayout(m_zeile1);

    m_zeile2 = new QHBoxLayout;
    m_zeile2->addStretch(1);
    aussen->addLayout(m_zeile2);

    m_meldung = wort(Style::kAmberText, this);
    m_meldung->setWordWrap(true);
    m_meldung->setVisible(false);
    aussen->addWidget(m_meldung);

    m_koerper = new QBoxLayout(QBoxLayout::LeftToRight);
    m_koerper->setSpacing(6);
    m_karte = new BakenKarte(this);
    m_karte->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    m_liste = new BakenListe(this);
    m_koerper->addWidget(m_karte, 1);
    m_koerper->addWidget(m_liste);
    aussen->addLayout(m_koerper, 1);
}

// Breit: alles in einer Zeile, die Liste rechts. Schmal: die Baender in
// einer eigenen Zeile, die Liste unter der Karte.
void BakenFenster::ordne(bool breit)
{
    if (m_angeordnet && breit == m_breit) { return; }
    m_angeordnet = true;
    m_breit = breit;

    m_zeile1->removeWidget(m_bandReihe);
    m_zeile2->removeWidget(m_bandReihe);
    // Schmal steht der Empfaenger nur im Hinweis am Start-Knopf: die Zeile
    // gehoert der laufenden Bake.
    m_empfaenger->setVisible(breit);
    if (breit) {
        m_zeile1->insertWidget(1, m_bandReihe);
        m_koerper->setDirection(QBoxLayout::LeftToRight);
        m_liste->setFixedWidth(kListeBreit);
        m_koerper->setStretch(0, 1);
        m_koerper->setStretch(1, 0);
    } else {
        m_zeile2->insertWidget(0, m_bandReihe);
        m_koerper->setDirection(QBoxLayout::TopToBottom);
        m_liste->setMinimumWidth(0);
        m_liste->setMaximumWidth(QWIDGETSIZE_MAX);
        m_koerper->setStretch(0, 3);
        m_koerper->setStretch(1, 2);
    }
}

void BakenFenster::setUhr(std::function<qint64()> utcMs)
{
    m_uhr = utcMs;
    m_monitor.setUhr(std::move(utcMs));
}

qint64 BakenFenster::jetzt() const
{
    return m_uhr ? m_uhr() : QDateTime::currentMSecsSinceEpoch();
}

void BakenFenster::umschalten()
{
    if (m_monitor.laeuft()) {
        beendeMessung();
        zeigeMeldung(QString());
        aktualisiere();
        return;
    }
    m_monitor.setEmpfang(nullptr);
    m_empfang = m_fabrik();
    m_monitor.setEmpfang(m_empfang.get());
    const QString name = empfaengerName();
    QString warum;
    if (m_monitor.starte(&warum)) {
        m_nameImBetrieb = name;
        zeigeMeldung(QString());
    } else {
        zeigeMeldung(warum.isEmpty() ? QStringLiteral("Cannot start") : warum);
    }
    aktualisiere();
}

void BakenFenster::beendeMessung()
{
    m_monitor.stoppe();
}

void BakenFenster::waehleBand(int band)
{
    m_monitor.setBandWahl(band);
    if (band >= 0) { m_letztesBand = band; }
    AppSettings::instance().setValue(QLatin1String(kBandSchluessel), band);
    aktualisiere();
}

void BakenFenster::zeigeMeldung(const QString& text)
{
    m_meldung->setText(text);
    m_meldung->setVisible(!text.isEmpty());
}

QString BakenFenster::meldung() const { return m_meldung->text(); }
QString BakenFenster::standText() const { return m_stand->text(); }
QString BakenFenster::empfaengerText() const { return m_empfaenger->text(); }

int BakenFenster::anzeigeBand() const
{
    if (m_monitor.laeuft()) { return m_monitor.band(); }
    if (m_monitor.bandWahl() >= 0) { return m_monitor.bandWahl(); }
    return m_letztesBand;
}

QString BakenFenster::empfaengerName() const
{
    if (!m_model || !m_model->isConnected()) { return QString(); }
    if (m_model->istFlexVerbunden()) { return QStringLiteral("2nd receiver"); }
    const SliceModel* s = m_model->activeSlice();
    return s ? QStringLiteral("Slice %1").arg(s->sliceLetter()) : QString();
}

void BakenFenster::aktualisiere()
{
    const bool laeuft = m_monitor.laeuft();
    const int band = anzeigeBand();
    const qint64 t = jetzt();

    const QString heim = AppSettings::stationGridSquare();
    if (heim != m_heim) {
        m_heim = heim;
        m_karte->setHeim(heim);
    }
    const QVector<Bakenansicht::Zeile> zeilen =
        Bakenansicht::baue(m_monitor, heim, m_status->aus(), t);
    m_karte->setStand(zeilen, band);
    m_liste->setStand(zeilen, band);

    m_start->setText(laeuft ? QStringLiteral("Stop") : QStringLiteral("Start"));
    m_start->setChecked(laeuft);

    for (int i = 0; i < m_baender.size(); ++i) {
        const int wahl = i == 0 ? Bakenmonitor::kReihum : i - 1;
        const bool gewaehlt = wahl == m_monitor.bandWahl();
        BandStil stil = gewaehlt ? Gewaehlt : Frei;
        if (!gewaehlt && i > 0 && m_monitor.bandWahl() == Bakenmonitor::kReihum
            && i - 1 == band) {
            stil = Laeuft;
        }
        // Ein Stylesheet je Halbsekunde waere Arbeit ohne Anlass.
        if (m_bandStil[i] != stil) {
            m_bandStil[i] = stil;
            m_baender[i]->setStyleSheet(pillenStil(stil));
        }
        m_baender[i]->setChecked(gewaehlt);
    }

    const QString name = laeuft ? m_nameImBetrieb : empfaengerName();
    m_empfaenger->setText(name.isEmpty() ? QString()
                                         : QStringLiteral("Receiver: %1").arg(name));
    m_start->setToolTip(name.isEmpty()
        ? QStringLiteral("Receive only")
        : QStringLiteral("Receive only, on %1").arg(name));

    QString stand;
    if (laeuft) {
        if (m_empfang && m_empfang->sendet()) {
            stand = QStringLiteral("%1 m · paused, transmitting").arg(bandKurz(band));
        } else {
            const auto& bake =
                Bakenplan::baken()[static_cast<size_t>(m_monitor.bakeJetzt())];
            const int rest = static_cast<int>(
                (Bakenplan::kSlotMs - (t - Bakenplan::slotBeginnMs(t)) + 999) / 1000);
            const QString kurz = QStringLiteral("%1 m · %2 · %3 s")
                                     .arg(bandKurz(band), QString::fromLatin1(bake.call))
                                     .arg(rest);
            const QString lang = QStringLiteral("%1 m · %2 %3 · %4 s")
                                     .arg(bandKurz(band), QString::fromLatin1(bake.call),
                                          QString::fromUtf8(bake.ort))
                                     .arg(rest);
            stand = m_stand->fontMetrics().horizontalAdvance(lang) <= m_stand->width()
                ? lang : kurz;
        }
    }
    m_stand->setText(stand);
}

void BakenFenster::reject()
{
    beendeMessung();
    QDialog::reject();
}

void BakenFenster::closeEvent(QCloseEvent* event)
{
    merkeLage();
    beendeMessung();
    QDialog::closeEvent(event);
}

void BakenFenster::showEvent(QShowEvent* event)
{
    QDialog::showEvent(event);
    m_status->holeWennAlt();
    m_takt->start();
    aktualisiere();
}

void BakenFenster::hideEvent(QHideEvent* event)
{
    // Die Messung laeuft weiter (Verbinden-Maske, Dock); nur die Anzeige
    // ruht, solange niemand sie sieht.
    m_takt->stop();
    QDialog::hideEvent(event);
}

void BakenFenster::moveEvent(QMoveEvent* event)
{
    QDialog::moveEvent(event);
    if (isVisible()) { merkeLage(); }
}

void BakenFenster::resizeEvent(QResizeEvent* event)
{
    QDialog::resizeEvent(event);
    ordne(width() >= kBreitAb);
    if (isVisible()) { merkeLage(); }
}

void BakenFenster::merkeLage()
{
    AppSettings::instance().setValue(QLatin1String(kLageSchluessel), saveGeometry());
}

void BakenFenster::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    Style::paintWindowPlate(p, rect());
}

} // namespace Longpath
