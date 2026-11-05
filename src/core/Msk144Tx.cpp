// =================================================================
// src/core/Msk144Tx.cpp  (Longpath)
// =================================================================
//
// Warum MSK144 einen Rahmen wiederholt statt eine Kurve abzuspielen:
// siehe Kopf von Msk144Tx.h.
//
// =================================================================
// Modification history (Longpath):
//   2026-11-05 — Original for Longpath by Martin Fischer (OE5SOS),
//                 AI-assisted via Anthropic Claude (Claude Code).
// =================================================================

#include "core/Msk144Tx.h"

#include "msk144_ldpc.h"

#include <QLoggingCategory>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

Q_LOGGING_CATEGORY(lcMsk144Tx, "longpath.msk144.tx")

namespace Longpath {

namespace {

/// Eine Periode, wenn der Aufrufer keine Dauer nennt.
constexpr int kPeriodeMs = 15000;

} // namespace

Msk144TxSource::Msk144TxSource(int micRateHz)
    : m_micRateHz(micRateHz > 0 ? micRateHz : 48000)
{
}

Msk144TxSource::~Msk144TxSource() = default;

bool Msk144TxSource::vorbereiten(const QString& text, Msk144Ldpc* nachrichten)
{
    // Erst aufhören, dann umbauen — sonst liest der Tonfaden mitten
    // im Austausch aus dem alten Feld (derselbe Grund wie bei
    // Ft8TxSource::vorbereiten).
    abbrechen();
    m_rahmen.clear();
    m_text.clear();

    if (nachrichten == nullptr) {
        qCWarning(lcMsk144Tx) << "MSK144 TX: keine Nachrichtenschicht";
        return false;
    }
    const QString sauber = text.trimmed();
    if (sauber.isEmpty()) { return false; }

    // `genmsk` erwartet einen beschreibbaren Puffer von 50 Zeichen,
    // mit Leerzeichen aufgefüllt — es streift vorne Leerzeichen ab
    // und liest bis 50.
    char nachricht[64] = {0};
    const QByteArray roh = sauber.toLatin1();
    const int n = std::min(roh.size(), qsizetype(50));
    std::memcpy(nachricht, roh.constData(), size_t(n));
    for (int i = n; i < 50; ++i) { nachricht[i] = ' '; }

    // ── Direkt in der Mikrofonrate, ohne Umtaster ──────────────────
    //
    // Der erste Entwurf baute den Rahmen bei 12 kHz und tastete auf
    // 48 kHz um. Das ging nicht: r8brains Polyphasenfilter muss
    // seine Verzögerungskette füllen, und bei **einem** Rahmen von
    // 864 Proben kommt nichts heraus — gemessen am 2026-11-05,
    // `vorbereiten` gab jedes Mal falsch zurück. Derselbe Effekt wie
    // im Empfang (dort die ersten 0,14 s, siehe Msk144Stream.h), nur
    // dass hier das ganze Stück kürzer ist als die Anlaufzeit.
    //
    // MSHV hat dafür einen Parameter, und zwar genau dafür:
    //
    //     dt   = 1.0 / (samfac * GEN_SAMPLE_RATE)
    //     nsps = 6 * koef_srate
    //
    // Mit `GEN_SAMPLE_RATE = 48000` und `koef_srate = 4` werden aus
    // 6 Proben je Symbol 24 — dieselbe Symboldauer, viermal so fein
    // abgetastet. 144 Symbole × 24 = **3456** Proben, genau ein
    // Rahmen bei 48 kHz.
    //
    // Damit entfällt der Umtaster auf der Sendeseite ganz. Ein
    // Rechenschritt weniger und eine Fehlerquelle weniger.
    const double koefSrate = double(m_micRateHz) / double(kAbtastrate);
    const int probenJeRahmen = int(std::lround(double(kRahmenProben)
                                               * koefSrate));

    // 256 Töne reichen: MSK144 braucht 144, `genmsk` nullt 234.
    int i4tone[256] = {0};
    std::vector<int> iwave(size_t(probenJeRahmen) + 1024, 0);

    // `samfac` 1.0, `mode` 0 (MSK144), `msk144ms` false (heutiges
    // Format, 77 Bit).
    const int erzeugt = nachrichten->genmsk(
        nachricht, 1.0, i4tone, true, iwave.data(), double(m_micRateHz),
        koefSrate, 0, 0, false);

    if (erzeugt != probenJeRahmen) {
        // Kein Rahmen heißt: nicht senden. Ein Rahmen aus Nullen
        // brächte Leistung auf die Antenne und übertrüge nichts.
        qCWarning(lcMsk144Tx).noquote()
            << QStringLiteral("MSK144 TX: \u201e%1\u201c ergab %2 Proben, "
                              "erwartet %3 \u2014 nicht gesendet")
                   .arg(sauber).arg(erzeugt).arg(probenJeRahmen);
        return false;
    }

    // Vom Ganzzahl-Maßstab des Kodierers auf Longpaths ±1.
    QVector<float> aus(probenJeRahmen);
    for (int i = 0; i < probenJeRahmen; ++i) {
        aus[i] = float(double(iwave[size_t(i)]) / kVollaussteuerung);
    }

    m_rahmen = std::move(aus);
    m_text = sauber;
    m_pos.store(0, std::memory_order_release);
    qCInfo(lcMsk144Tx).noquote()
        << QStringLiteral("MSK144 TX: „%1“ — %2 Proben je Rahmen "
                              "bei %3 Hz")
               .arg(m_text).arg(m_rahmen.size()).arg(m_micRateHz);
    return true;
}

void Msk144TxSource::starten(int dauerMs)
{
    if (m_rahmen.isEmpty()) { return; }
    const int ms = (dauerMs > 0) ? dauerMs : kPeriodeMs;
    const qint64 proben = qint64(ms) * m_micRateHz / 1000;
    m_restProben.store(int(std::min<qint64>(proben, 0x7FFFFFFF)),
                       std::memory_order_release);
    m_pos.store(0, std::memory_order_release);
    m_laeuft.store(true, std::memory_order_release);
}

void Msk144TxSource::abbrechen()
{
    m_laeuft.store(false, std::memory_order_release);
    m_restProben.store(0, std::memory_order_release);
    m_pos.store(0, std::memory_order_release);
}

int Msk144TxSource::pullSamples(float* dst, int n)
{
    if (!dst || n <= 0) { return 0; }

    if (!m_laeuft.load(std::memory_order_acquire) || m_rahmen.isEmpty()) {
        std::memset(dst, 0, size_t(n) * sizeof(float));
        return n;
    }

    const int rahmen = m_rahmen.size();
    int pos = m_pos.load(std::memory_order_acquire);
    int rest = m_restProben.load(std::memory_order_acquire);

    int geschrieben = 0;
    while (geschrieben < n && rest > 0) {
        // ── Hier wiederholt sich der Rahmen ───────────────────────
        //
        // `Ft8TxSource` läuft an dieser Stelle aus der Kurve heraus
        // und hört auf. MSK144 fängt vorne wieder an: die
        // Gegenstation hört nur die Bruchteile einer Sekunde, in
        // denen eine Meteorspur da ist, und in denen muss ein
        // ganzer Rahmen liegen.
        if (pos >= rahmen) { pos = 0; }
        const int da = std::min(std::min(n - geschrieben, rahmen - pos), rest);
        std::memcpy(dst + geschrieben, m_rahmen.constData() + pos,
                    size_t(da) * sizeof(float));
        geschrieben += da;
        pos += da;
        rest -= da;
    }

    m_pos.store(pos, std::memory_order_release);
    m_restProben.store(rest, std::memory_order_release);

    if (geschrieben < n) {
        // Dauer um: den Rest still füllen und aufhören. Der Sender
        // bleibt getastet, bis ihn jemand abschaltet — das ist mit
        // Absicht nicht Sache dieser Klasse (siehe Kopf).
        std::memset(dst + geschrieben, 0,
                    size_t(n - geschrieben) * sizeof(float));
        m_laeuft.store(false, std::memory_order_release);
    }
    return n;
}

} // namespace Longpath
