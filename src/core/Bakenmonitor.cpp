// =================================================================
// src/core/Bakenmonitor.cpp  (Longpath)
// =================================================================
//
// Longpath-original. Beschreibung: Bakenmonitor.h.
//
// =================================================================
// Modification history (Longpath):
//   2026-12-08 — Original fuer Longpath von Martin Fischer (OE5SOS),
//                 KI-gestuetzt ueber Anthropic Claude.
//   2026-12-08 — Die Zeile sagt, warum eine Bake abgelehnt wurde.
//                 Martin Fischer (OE5SOS), KI-gestuetzt ueber Anthropic
//                 Claude.
//   2026-12-08 — Protokollzeilen je Schlitz, Start, Stopp, Bandwechsel.
//                 Martin Fischer (OE5SOS), KI-gestuetzt ueber Anthropic
//                 Claude.
// =================================================================

#include "core/Bakenmonitor.h"

#include "core/LogCategories.h"

#include <QDateTime>
#include <QStringList>
#include <QThread>
#include <QTimer>

#include <algorithm>
#include <memory>
#include <utility>

namespace Longpath {

namespace {
constexpr int kProbenJeMs = Bakenmessung::kRate / 1000;
/// So viel Ton wird aufbewahrt.
constexpr int kPufferMs = 25000;
/// Fehlt mehr Ton als das, wird die Luecke mit Stille aufgefuellt, damit
/// die Zeitzuordnung danach weiter stimmt (die Messung erkennt die Stille
/// und sagt „keine Messung").
constexpr int kLueckeMs = 400;

QString uhrzeit(qint64 utcMs)
{
    return QDateTime::fromMSecsSinceEpoch(utcMs).toUTC()
        .toString(QStringLiteral("HH:mm:ss"));
}

QString komma(double wert, int stellen = 1)
{
    return QString::number(wert, 'f', stellen);
}

/// -200 heisst: gar nicht gemessen.
QString pegel(float dbfs)
{
    return dbfs <= -199.0f ? QStringLiteral("?") : komma(dbfs);
}
} // namespace

QString Bakenmonitor::bandText() const
{
    const double traegerHz = Bakenplan::kFrequenzHz[static_cast<size_t>(m_band)];
    return QStringLiteral("%1 (Baken %2 MHz, Bandwahl %3)")
        .arg(Bakenplan::bandName(m_band), komma(traegerHz / 1.0e6, 3),
             m_bandWahl == kReihum ? QStringLiteral("Auto")
                                   : Bakenplan::bandName(m_bandWahl));
}

void Bakenmonitor::protokolliere(const Messung& m) const
{
    const Bakenmessung::Ergebnis& e = m.ergebnis;
    const QString kopf = QStringLiteral("Bakenmonitor: Schlitz %1 UTC %2 %3 —")
        .arg(uhrzeit(m.slotBeginnMs), Bakenplan::bandName(m.band),
             QString::fromLatin1(Bakenplan::baken()[static_cast<size_t>(m.bake)].call));
    const QString roh = QStringLiteral(
        "| Proben %1 (null %2), Spitze %3 dBFS, Rauschboden %4 dBFS/500 Hz")
        .arg(e.proben).arg(e.nullProben)
        .arg(pegel(e.spitzeDbfs), pegel(e.rauschenDbfs));

    if (m.grund == OhneGrund::Angefangen) {
        qCInfo(lcBaken).noquote() << kopf
            << "nicht gemessen: mitten im Schlitz gestartet oder umgestellt";
        return;
    }
    if (m.grund == OhneGrund::Gesendet) {
        qCInfo(lcBaken).noquote() << kopf << "nicht gemessen: gesendet";
        return;
    }
    if (e.befund == Bakenmessung::Befund::OhneDaten) {
        const QString warum = *e.ohneDaten != '\0'
            ? QString::fromLatin1(e.ohneDaten)
            : QStringLiteral("kein Ton im Puffer");
        qCInfo(lcBaken).noquote() << kopf
            << QStringLiteral("nicht gemessen: %1").arg(warum) << roh;
        return;
    }

    QString befund;
    if (e.befund == Bakenmessung::Befund::Gehoert) {
        static const char* const kStufen[Bakenplan::kStriche] = {
            "100 W", "10 W", "1 W", "0.1 W"};
        QStringList stufen;
        for (int k = 0; k < e.striche; ++k) {
            stufen << QStringLiteral("%1: %2 dB")
                          .arg(QLatin1String(kStufen[k]),
                               komma(e.strichDb[static_cast<size_t>(k)]));
        }
        befund = QStringLiteral("gehoert, %1/%2 Striche, S/N %3")
            .arg(e.striche).arg(Bakenplan::kStriche)
            .arg(stufen.join(QStringLiteral(", ")));
    } else {
        QString woran;
        switch (e.abgelehnt) {
        case Bakenmessung::Ablehnung::GueteZuKlein:
            woran = QStringLiteral("Guete zu klein");
            break;
        case Bakenmessung::Ablehnung::OhneRufzeichen:
            woran = QStringLiteral("Rufzeichen passt nicht");
            break;
        case Bakenmessung::Ablehnung::StrichZuSchwach:
            woran = QStringLiteral("100-W-Strich zu schwach");
            break;
        case Bakenmessung::Ablehnung::KeinTreffer:
        case Bakenmessung::Ablehnung::Keine:
            woran = QStringLiteral("nichts passt zur Schablone");
            break;
        }
        befund = QStringLiteral("nicht gehoert (%1)").arg(woran);
    }
    QString suche;
    if (e.guete > 0.0f) {
        suche = QStringLiteral("; Guete %1 (ab %2), Rufzeichen %3 (ab %4), "
                               "Ton %5 Hz, Versatz %6 ms")
                    .arg(komma(e.guete, 2),
                         komma(Bakenmessung::kSchwelleSchablone, 2),
                         komma(e.ruf, 2), komma(e.rufNoetig, 2),
                         komma(e.tonHz, 0))
                    .arg(e.versatzMs);
    }
    if (e.fremdGuete > 0.0f) {
        suche += QStringLiteral("; verworfen, weil ausserhalb von Ton +-%1 Hz / "
                                "Versatz %2..%3 ms: Guete %4, Ton %5 Hz, "
                                "Versatz %6 ms")
                     .arg(komma(Bakenmessung::kTreffHz, 0))
                     .arg(Bakenmessung::kTreffVonMs)
                     .arg(Bakenmessung::kTreffBisMs)
                     .arg(komma(e.fremdGuete, 2), komma(e.fremdTonHz, 0))
                     .arg(e.fremdVersatzMs);
    }
    qCInfo(lcBaken).noquote() << kopf << befund + suche << roh;
}

Bakenmonitor::Bakenmonitor(QObject* parent)
    : QObject(parent)
{
    m_takt = new QTimer(this);
    m_takt->setInterval(kTaktMs);
    connect(m_takt, &QTimer::timeout, this, &Bakenmonitor::tick);
}

Bakenmonitor::~Bakenmonitor()
{
    stoppe();
    for (QThread* rechner : m_rechner) {
        rechner->wait();
        delete rechner;
    }
}

void Bakenmonitor::setUhr(std::function<qint64()> utcMs)
{
    m_uhr = std::move(utcMs);
}

void Bakenmonitor::setEmpfang(BakenEmpfang* empfang)
{
    if (m_laeuft) { return; }
    m_empfang = empfang;
}

qint64 Bakenmonitor::jetzt() const
{
    return m_uhr ? m_uhr() : QDateTime::currentMSecsSinceEpoch();
}

int Bakenmonitor::gewuenschtesBand(qint64 utcMs) const
{
    if (m_bandWahl >= 0) { return m_bandWahl; }
    const qint64 zyklen =
        (Bakenplan::zyklusBeginnMs(utcMs) - m_startZyklusMs) / Bakenplan::kZyklusMs;
    return static_cast<int>(std::max<qint64>(0, zyklen) % Bakenplan::kBaender);
}

void Bakenmonitor::setBandWahl(int band)
{
    const int neu = (band >= 0 && band < Bakenplan::kBaender) ? band : kReihum;
    if (neu == m_bandWahl) { return; }
    m_bandWahl = neu;
    if (m_laeuft) {
        qCInfo(lcBaken).noquote() << "Bakenmonitor: Bandwahl"
            << (neu == kReihum ? QStringLiteral("Auto") : Bakenplan::bandName(neu));
        const qint64 t = jetzt();
        // Reihum faengt wieder auf dem Band an, das gerade steht.
        if (m_bandWahl == kReihum) {
            m_startZyklusMs = Bakenplan::zyklusBeginnMs(t)
                - static_cast<qint64>(m_band) * Bakenplan::kZyklusMs;
        }
        const int ziel = gewuenschtesBand(t);
        if (ziel != m_band && !m_empfang->sendet()) {
            stimmeAuf(ziel);
            qCInfo(lcBaken).noquote() << "Bakenmonitor: Bandwechsel auf"
                << bandText() << "—" << m_empfang->name();
            m_slot.band = ziel;
            m_slot.grund = OhneGrund::Angefangen;
        }
    }
    emit zustandGeaendert();
}

void Bakenmonitor::stimmeAuf(int band)
{
    m_band = band;
    m_empfang->stimme(Bakenplan::kFrequenzHz[static_cast<size_t>(band)]);
    emit abgestimmt(band);
}

bool Bakenmonitor::starte(QString* warum)
{
    if (m_laeuft) { return true; }
    if (m_empfang == nullptr) {
        if (warum) { *warum = QStringLiteral("No receiver"); }
        return false;
    }
    if (m_empfang->sendet()) {
        if (warum) { *warum = QStringLiteral("Transmitting"); }
        qCInfo(lcBaken).noquote() << "Bakenmonitor: Start abgelehnt — es wird gesendet";
        return false;
    }
    QString grund;
    if (!m_empfang->beginne(&grund)) {
        qCInfo(lcBaken).noquote() << "Bakenmonitor: Start abgelehnt —" << grund;
        if (warum) { *warum = grund; }
        return false;
    }

    const qint64 t = jetzt();
    m_laeuft = true;
    m_startZyklusMs = Bakenplan::zyklusBeginnMs(t);
    m_ton.clear();
    m_tonEndeMs = t;
    m_wartend.clear();

    m_slot = Slot{};
    m_slot.beginnMs = Bakenplan::slotBeginnMs(t);
    m_slot.band = gewuenschtesBand(t);
    // Mitten hinein gestartet: dieser Slot ist keine Messung.
    if (t - m_slot.beginnMs > 100) { m_slot.grund = OhneGrund::Angefangen; }
    stimmeAuf(m_slot.band);
    qCInfo(lcBaken).noquote()
        << QStringLiteral("Bakenmonitor: Start %1 — %2, Ton erwartet bei %3 Hz")
               .arg(bandText(), m_empfang->name(), komma(m_empfang->tonHz(), 0));
    m_takt->start();
    emit zustandGeaendert();
    return true;
}

void Bakenmonitor::stoppe()
{
    if (!m_laeuft) { return; }
    m_takt->stop();
    m_laeuft = false;
    qCInfo(lcBaken).noquote()
        << QStringLiteral("Bakenmonitor: Stopp %1 — %2, offene Schlitze "
                          "verworfen: %3")
               .arg(Bakenplan::bandName(m_band), m_empfang->name())
               .arg(m_wartend.size() + 1);
    m_wartend.clear();
    m_ton.clear();
    m_empfang->beende();
    emit zustandGeaendert();
}

void Bakenmonitor::holeTon(qint64 utcMs)
{
    std::array<float, 9600> stueck{};
    std::vector<float> neu;
    for (int runde = 0; runde < 20; ++runde) {
        const int n = m_empfang->liesTon(stueck.data(), static_cast<int>(stueck.size()));
        if (n <= 0) { break; }
        neu.insert(neu.end(), stueck.begin(), stueck.begin() + n);
        if (n < static_cast<int>(stueck.size())) { break; }
    }
    if (neu.empty()) { return; }

    const qint64 vergangen = utcMs - m_tonEndeMs;
    const qint64 luecke = vergangen - static_cast<qint64>(neu.size()) / kProbenJeMs;
    if (luecke > kLueckeMs) {
        const qint64 fuellMs = std::min<qint64>(luecke, kPufferMs);
        m_ton.insert(m_ton.end(), static_cast<size_t>(fuellMs * kProbenJeMs), 0.0f);
    }
    m_ton.insert(m_ton.end(), neu.begin(), neu.end());
    m_tonEndeMs = utcMs;

    const size_t hoechstens = static_cast<size_t>(kPufferMs) * kProbenJeMs;
    if (m_ton.size() > hoechstens) {
        m_ton.erase(m_ton.begin(),
                    m_ton.begin() + static_cast<std::ptrdiff_t>(m_ton.size() - hoechstens));
    }
}

void Bakenmonitor::tick()
{
    if (!m_laeuft) { return; }
    const QString verloren = m_empfang->abbruchGrund();
    if (!verloren.isEmpty()) {
        qCInfo(lcBaken).noquote() << "Bakenmonitor: abgebrochen —" << verloren;
        stoppe();
        emit abgebrochen(verloren);
        return;
    }
    const qint64 t = jetzt();
    const bool sendet = m_empfang->sendet();
    holeTon(t);

    if (sendet) { m_slot.grund = OhneGrund::Gesendet; }

    const qint64 beginn = Bakenplan::slotBeginnMs(t);
    if (beginn != m_slot.beginnMs) {
        // Zwischendrin geschlafen (Rechner im Ruhezustand): der alte Slot
        // ist nichts mehr wert.
        if (beginn - m_slot.beginnMs > Bakenplan::kSlotMs
            && m_slot.grund == OhneGrund::Keiner) {
            m_slot.grund = OhneGrund::KeinTon;
        }
        if (beginn - m_slot.beginnMs > Bakenplan::kSlotMs) {
            qCInfo(lcBaken).noquote()
                << QStringLiteral("Bakenmonitor: %1 s ohne Takt (Rechner geschlafen "
                                  "oder Uhr gesprungen) — Schlitze dazwischen fehlen")
                       .arg((beginn - m_slot.beginnMs) / 1000);
        }
        m_wartend.push_back(m_slot);

        m_slot = Slot{};
        m_slot.beginnMs = beginn;
        const int ziel = gewuenschtesBand(t);
        if (sendet) {
            m_slot.grund = OhneGrund::Gesendet;   // und nicht umstimmen
        } else if (ziel != m_band) {
            stimmeAuf(ziel);
            qCInfo(lcBaken).noquote() << "Bakenmonitor: Bandwechsel auf"
                << bandText() << "—" << m_empfang->name();
        }
        m_slot.band = m_band;
    }

    while (!m_wartend.empty() && t >= m_wartend.front().beginnMs + kAuswertungMs) {
        const Slot fertig = m_wartend.front();
        m_wartend.erase(m_wartend.begin());
        werteAus(fertig);
        if (!m_laeuft) { return; }
    }
}

void Bakenmonitor::werteAus(const Slot& slot)
{
    Messung m;
    m.slotBeginnMs = slot.beginnMs;
    m.band = slot.band;
    m.bake = Bakenplan::bakeImSlot(Bakenplan::slotImZyklus(slot.beginnMs), slot.band);
    m.grund = slot.grund;

    if (m.grund == OhneGrund::Keiner) {
        const qint64 n = static_cast<qint64>(m_ton.size());
        const qint64 von = n - (m_tonEndeMs - slot.beginnMs) * kProbenJeMs;
        const qint64 bis = std::min<qint64>(
            n, von + static_cast<qint64>(kAuswertungMs) * kProbenJeMs);
        if (von >= 0 && bis > von) {
            Bakenmessung::Auftrag auftrag;
            auftrag.call = QString::fromLatin1(
                Bakenplan::baken()[static_cast<size_t>(m.bake)].call);
            auftrag.tonHz = m_empfang->tonHz();
            std::vector<float> stueck(m_ton.begin() + von, m_ton.begin() + bis);
            if (!m_imHintergrund) {
                m.ergebnis = Bakenmessung::messe(
                    stueck.data(), static_cast<int>(stueck.size()), auftrag);
                uebernimm(m);
                return;
            }
            // Der Faden bekommt nur Kopien und fasst `this` nicht an.
            auto ergebnis = std::make_shared<Bakenmessung::Ergebnis>();
            QThread* rechner = QThread::create(
                [stueck = std::move(stueck), auftrag, ergebnis]() {
                    *ergebnis = Bakenmessung::messe(
                        stueck.data(), static_cast<int>(stueck.size()), auftrag);
                });
            m_rechner.push_back(rechner);
            connect(rechner, &QThread::finished, this,
                    [this, rechner, ergebnis, m]() mutable {
                std::erase(m_rechner, rechner);
                rechner->wait();
                rechner->deleteLater();
                if (!m_laeuft) {
                    qCInfo(lcBaken).noquote() << "Bakenmonitor: Schlitz"
                        << uhrzeit(m.slotBeginnMs)
                        << "UTC verworfen: Monitor angehalten";
                    return;
                }
                m.ergebnis = *ergebnis;
                uebernimm(m);
            });
            rechner->start();
            return;
        }
    }
    uebernimm(m);
}

void Bakenmonitor::uebernimm(Messung m)
{
    if (m.grund == OhneGrund::Keiner
        && m.ergebnis.befund == Bakenmessung::Befund::OhneDaten) {
        m.grund = OhneGrund::KeinTon;
    }

    // „Keine Messung" verdraengt keine fruehere echte Messung.
    std::optional<Messung>& platz =
        m_letzte[static_cast<size_t>(m.bake)][static_cast<size_t>(m.band)];
    if (m.ergebnis.befund != Bakenmessung::Befund::OhneDaten || !platz
        || platz->ergebnis.befund == Bakenmessung::Befund::OhneDaten) {
        platz = m;
    }
    m_verlauf.append(m);
    if (m_verlauf.size() > kVerlaufMax) { m_verlauf.removeFirst(); }
    protokolliere(m);
    emit gemessen(m.bake, m.band);
}

int Bakenmonitor::bakeJetzt() const
{
    if (!m_laeuft) { return -1; }
    return Bakenplan::bakeImSlot(Bakenplan::slotImZyklus(jetzt()), m_band);
}

const Bakenmonitor::Messung* Bakenmonitor::letzte(int bake, int band) const
{
    if (bake < 0 || bake >= Bakenplan::kBaken || band < 0 || band >= Bakenplan::kBaender) {
        return nullptr;
    }
    const std::optional<Messung>& platz =
        m_letzte[static_cast<size_t>(bake)][static_cast<size_t>(band)];
    return platz ? &*platz : nullptr;
}

void Bakenmonitor::vergiss()
{
    m_letzte = {};
    m_verlauf.clear();
    emit zustandGeaendert();
}

} // namespace Longpath
