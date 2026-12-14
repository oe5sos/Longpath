// =================================================================
// src/core/FlexVitaReader.cpp  (Longpath)
// =================================================================
//
// Herkunft, Lizenz und das Messprotokoll: siehe FlexVitaReader.h und
// docs/protocols/flex-vita49-gemessen.md.
// Ported from AetherSDR src/core/PanadapterStream.cpp,
// src/core/VitaBinCoverage.h and src/core/VitaTileFrequency.h at
// d58e2b8a (GPLv3, primary author Jeremy [KK7GWY]) — project-level
// citation per docs/attribution/HOW-TO-PORT.md rule 6.
//
// =================================================================
// Modification history (Longpath):
//   2026-10-18 — Ported to Longpath by Martin Fischer, AI-assisted via
//                 Anthropic Claude (Cowork).
//   2026-11-18 — meterScaled: degC durch 64 (Abkuehlkurve an der
//                 Maschine + AetherSDR MeterModel.cpp). Martin Fischer,
//                 AI-assisted via Anthropic Claude.
// =================================================================

#include "FlexVitaReader.h"

#include <QLoggingCategory>
#include <QtEndian>

#include <algorithm>
#include <cstring>

namespace Longpath {

Q_LOGGING_CATEGORY(lcFlexVita, "longpath.flex.vita", QtInfoMsg)

namespace {

inline const uchar* bytes(const QByteArray& b)
{
    return reinterpret_cast<const uchar*>(b.constData());
}

}  // namespace

// ─── FlexVita: Kopf und Unterkoepfe ──────────────────────────────────

namespace FlexVita {

Header parseHeader(const QByteArray& datagram)
{
    Header h;
    if (datagram.size() < kHeaderBytes) {
        return h;
    }
    const uchar* u = bytes(datagram);

    const quint32 word0 = qFromBigEndian<quint32>(u + 0);
    h.packetType     = static_cast<quint8>((word0 >> 28) & 0xF);
    h.classIdPresent = ((word0 >> 27) & 1) != 0;
    // Das T-Bit. Im Mitschnitt UEBERALL 0 — die vier Null-Byte am Ende
    // sind also Fuellung, kein angekuendigter Anhang. Es wird hier
    // gelesen und weitergegeben, aber nirgends zum Zaehlen benutzt:
    // gezaehlt wird am Unterkopf (siehe Kopf von FlexVitaReader.h,
    // Punkt 2).
    h.trailerPresent = ((word0 >> 26) & 1) != 0;
    h.counter        = static_cast<quint8>((word0 >> 16) & 0xF);
    h.sizeWords      = static_cast<int>(word0 & 0xFFFF);
    h.sizeBytes      = h.sizeWords * 4;

    h.streamId            = qFromBigEndian<quint32>(u + 4);
    h.infoClass           = qFromBigEndian<quint16>(u + 12);
    h.packetClass         = qFromBigEndian<quint16>(u + 14);
    h.timestampSeconds    = qFromBigEndian<quint32>(u + 16);
    h.timestampFractional = qFromBigEndian<quint64>(u + 20);

    // Byte 8-11: pad + OUI 00-1C-2D (FlexRadio Systems). Zusammen mit
    // der Info-Klasse „SL" ist das die einzige Stelle, an der sich ein
    // FlexRadio-Paket von anderem Verkehr unterscheiden laesst.
    static const QByteArray kOuiBlock = QByteArray::fromHex("00001c2d");
    if (datagram.mid(8, 4) != kOuiBlock || h.infoClass != kInfoClassSl) {
        return h;   // valid bleibt false
    }

    h.valid = true;
    return h;
}

FftSubHeader parseFftSubHeader(const QByteArray& datagram)
{
    FftSubHeader s;
    if (datagram.size() < kHeaderBytes + kFftSubBytes) {
        return s;
    }
    const uchar* sub = bytes(datagram) + kHeaderBytes;

    // From AetherSDR PanadapterStream.cpp:898-903 [@d58e2b8a].
    s.startBin   = qFromBigEndian<quint16>(sub + 0);
    s.numBins    = qFromBigEndian<quint16>(sub + 2);
    s.binSize    = qFromBigEndian<quint16>(sub + 4);
    s.totalBins  = qFromBigEndian<quint16>(sub + 6);
    s.frameIndex = qFromBigEndian<quint32>(sub + 8);

    // From AetherSDR PanadapterStream.cpp:905 + :911 — null ist kein
    // Rahmen, und eine andere Binbreite als uint16 kann dieser Leser
    // nicht (gemessen ist binSize immer 2).
    if (s.numBins == 0 || s.binSize != sizeof(quint16) || s.totalBins == 0) {
        return s;
    }
    s.valid = true;
    return s;
}

TileSubHeader parseTileSubHeader(const QByteArray& datagram)
{
    TileSubHeader s;
    if (datagram.size() < kHeaderBytes + kTileSubBytes) {
        return s;
    }
    const uchar* sub = bytes(datagram) + kHeaderBytes;

    // From AetherSDR PanadapterStream.cpp:1025-1035 [@d58e2b8a].
    s.frameLowFreqRaw  = qFromBigEndian<qint64>(sub + 0);
    s.binBandwidthRaw  = qFromBigEndian<qint64>(sub + 8);
    s.lineDurationMs   = qFromBigEndian<quint32>(sub + 16);
    s.tileWidth        = qFromBigEndian<quint16>(sub + 20);
    s.tileHeight       = qFromBigEndian<quint16>(sub + 22);
    s.timecode         = qFromBigEndian<quint32>(sub + 24);
    s.autoBlackLevel   = qFromBigEndian<quint32>(sub + 28);
    s.totalBinsInFrame = qFromBigEndian<quint16>(sub + 32);
    s.firstBinIndex    = qFromBigEndian<quint16>(sub + 34);

    s.lowFreqMhz      = vitaFrequencyToMhz(s.frameLowFreqRaw);
    s.binBandwidthMhz = vitaFrequencyToMhz(s.binBandwidthRaw);

    // From AetherSDR PanadapterStream.cpp:1037.
    if (s.tileWidth == 0 || s.tileHeight == 0 || s.totalBinsInFrame == 0) {
        return s;
    }
    s.valid = true;
    return s;
}

// From AetherSDR VitaTileFrequency.h [@d58e2b8a] — Hz × 2²⁰ → MHz,
// BEDINGUNGSLOS. Die Geschichte dort ist eine Warnung: der erste
// Leser teilte und verwarf das Ergebnis als „unvernuenftig" ueber
// 1000 MHz, las es dann als glatte Hz — und zerstoerte damit jede
// Transverter-Kachel ueber 1 GHz. Eine spaetere Groessenheuristik nahm
// die Decke weg und brach dafuer nahe DC (deren #4412). Also keine
// Heuristik: der Feldtyp ist bekannt.
double vitaFrequencyToMhz(qint64 raw)
{
    constexpr double kVitaFrequencyToMhz = 1048576.0 * 1e6;   // 2²⁰ · 1e6
    return static_cast<double>(raw) / kVitaFrequencyToMhz;
}

// From AetherSDR VitaBinCoverage.h:11-21 [@d58e2b8a].
int boundedPayloadValueCount(int declaredValues, int bytesPerValue,
                             int availableBytes)
{
    if (declaredValues <= 0 || bytesPerValue <= 0
        || availableBytes < bytesPerValue) {
        return 0;
    }
    return std::min(declaredValues, availableBytes / bytesPerValue);
}

// From AetherSDR PanadapterStream.cpp:969 + :986-993 [@d58e2b8a].
float binToDbm(quint16 bin, double minDbm, double maxDbm, int yPixels)
{
    const double range = maxDbm - minDbm;
    if (range <= 0.0) {
        return static_cast<float>(minDbm);
    }
    // `yPix = max(yPixels, 2)` — unter 2 waere der Teiler null.
    const double yPix = static_cast<double>(std::max(yPixels, 2));
    const double pixel = std::clamp(static_cast<double>(bin), 0.0, yPix - 1.0);
    const double dbm = maxDbm - (pixel / (yPix - 1.0)) * range;
    return static_cast<float>(std::clamp(dbm, minDbm, maxDbm));
}

QVector<float> binsToDbm(const QVector<quint16>& bins,
                         double minDbm, double maxDbm, int yPixels)
{
    QVector<float> out;
    out.reserve(bins.size());
    for (const quint16 b : bins) {
        out.append(binToDbm(b, minDbm, maxDbm, yPixels));
    }
    return out;
}

// From AetherSDR PanadapterStream.cpp:1093-1095 [@d58e2b8a].
QVector<FlexMeterSample> meterSamples(const QByteArray& datagram)
{
    QVector<FlexMeterSample> out;
    const Header h = parseHeader(datagram);
    if (!h.valid) {
        return out;
    }
    const int rumpf = datagram.size() - kHeaderBytes;
    // In allen 653 gemessenen Paketen war der Rumpf durch 4 teilbar.
    // Ein Rest heisst: wir haben den Aufbau falsch verstanden oder das
    // Paket ist beschaedigt — dann lieber nichts melden als die
    // Haelfte eines Paares.
    if (rumpf <= 0 || (rumpf % 4) != 0) {
        return out;
    }
    const uchar* p = reinterpret_cast<const uchar*>(datagram.constData())
                     + kHeaderBytes;
    const int paare = rumpf / 4;
    out.reserve(paare);
    for (int i = 0; i < paare; ++i) {
        FlexMeterSample s;
        s.index = qFromBigEndian<quint16>(p + i * 4);
        s.raw   = static_cast<qint16>(qFromBigEndian<quint16>(p + i * 4 + 2));
        out.append(s);
    }
    return out;
}

std::optional<double> meterScaled(qint16 raw, const QString& unit)
{
    // Belegt (§5b): dB-artige Werte und SWR durch 128.
    // `SWR` kam als roh 128 = genau 1,000; die dB-Werte landeten auf
    // glatten Grenzen (-150,000; -120,000; 0,000).
    if (unit.compare(QLatin1String("dBm"), Qt::CaseInsensitive) == 0
        || unit.compare(QLatin1String("dBFS"), Qt::CaseInsensitive) == 0
        || unit.compare(QLatin1String("SWR"), Qt::CaseInsensitive) == 0) {
        return static_cast<double>(raw) / 128.0;
    }
    // Belegt (§5b) ueber den erklaerten Bereich: /128 liegt fuer beide
    // Schienen ausserhalb von 10,5…15,0, /256 innerhalb.
    if (unit.compare(QLatin1String("Volts"), Qt::CaseInsensitive) == 0) {
        return static_cast<double>(raw) / 256.0;
    }
    // degC: durch 64. Belegt am 2026-11-18, auf zwei Wegen, die nichts
    // voneinander wissen:
    //
    //   1. Die Abkuehlkurve an Martins Maschine (Protokoll desselben
    //      Tages, `PATEMP`): nach einer halben Stunde ohne Sendung lief
    //      der Rohwert auf 1405 aus und blieb dort (13:09 roh 1412,
    //      13:13 roh 1405, Endstufenstrom 0); unter FT8 stieg er bis
    //      2479. Mit /64 sind das 22,0 Grad in Ruhe und 38,7 Grad warm.
    //      Mit /128 waeren es 11,0 Grad und mit /256 5,5 Grad — eine
    //      eingeschaltete Maschine, die kaelter ist als das Zimmer, in
    //      dem sie steht, gibt es nicht. Der Bereich, den die Maschine
    //      erklaert, trennte die Teiler nicht; die Zimmertemperatur
    //      tut es.
    //   2. From AetherSDR MeterModel.cpp:303-304 [@d58e2b8a] — dort aus
    //      FlexLib Meter.cs UpdateValue(): degF/degC → raw / 64.0.
    //
    // NICHT belegt bleibt: gegen die Anzeige von SmartSDR ist die Zahl
    // nie gelesen worden. degF ist an dieser Maschine nie vorgekommen
    // und bleibt darum unten ohne Zahl.
    if (unit.compare(QLatin1String("degC"), Qt::CaseInsensitive) == 0) {
        return static_cast<double>(raw) / 64.0;
    }
    // RPM, Amps und alles Unbekannte: NICHT belegt. Dort liegen
    // mehrere Teiler im erklaerten Bereich, der Bereich entscheidet
    // also nichts. Eine Zahl auszugeben, die nur plausibel aussieht,
    // waere eine Messung behaupten, die niemand gemacht hat.
    return std::nullopt;
}

float tileColourValue(quint16 raw)
{
    return static_cast<float>(static_cast<qint16>(raw)) / 128.0f;
}

// From AetherSDR VitaBinCoverage.h:28-48 [@d58e2b8a] — die Pruefung
// ist eng gefasst, damit ein echtes uebersteuertes Signal nicht fuer
// den Platzhalter der Maschine gehalten wird: nur bei echtem Wachstum,
// mindestens 16 neue Bins, Anhang fast ganz null UND der alte Teil
// NICHT von Nullen beherrscht.
bool hasZeroFilledFftGrowthSuffix(const QVector<quint16>& bins,
                                  int previousAcceptedBins)
{
    if (previousAcceptedBins <= 0 || previousAcceptedBins >= bins.size()) {
        return false;
    }
    const int suffixBins = bins.size() - previousAcceptedBins;
    if (suffixBins < 16) {
        return false;
    }
    const int prefixZeros = static_cast<int>(std::count(
        bins.cbegin(), bins.cbegin() + previousAcceptedBins, quint16{0}));
    const int suffixZeros = static_cast<int>(std::count(
        bins.cbegin() + previousAcceptedBins, bins.cend(), quint16{0}));

    return suffixZeros * 10 >= suffixBins * 9
        && prefixZeros * 10 < previousAcceptedBins;
}

QVector<float> narrowAudioSamples(const QByteArray& datagram)
{
    QVector<float> out;
    if (datagram.size() <= kHeaderBytes) {
        return out;
    }
    // KEIN Unterkopf und KEINE Fuellung: nach dem Kopf direkt die
    // Werte. Gemessen: 1052 Byte = 28 + 1024 = 128 Rahmen
    // float32-Stereo, genau aufgehend.
    const int payloadBytes = datagram.size() - kHeaderBytes;
    const int count = payloadBytes / 4;
    if (count <= 0) {
        return out;
    }
    const uchar* src = bytes(datagram) + kHeaderBytes;

    out.resize(count);
    for (int i = 0; i < count; ++i) {
        // From AetherSDR PanadapterStream.cpp:1153-1156 — die Bytes
        // umdrehen und als float32 deuten, nicht ueber int16 rechnen.
        const quint32 u = qFromBigEndian<quint32>(src + i * 4);
        float f = 0.0f;
        std::memcpy(&f, &u, 4);
        out[i] = f;
    }
    return out;
}

Ausschnitt aufKachelZentriert(double panTiefHz, double panHochHz,
                              double kachelTiefHz, double kachelHochHz,
                              double schwelleHz)
{
    Ausschnitt a{panTiefHz, panHochHz, false};
    if (!(panHochHz > panTiefHz) || !(kachelHochHz > kachelTiefHz)) {
        return a;
    }
    const double kachelMitte = (kachelTiefHz + kachelHochHz) * 0.5;
    const double panMitte    = (panTiefHz + panHochHz) * 0.5;
    if (std::abs(kachelMitte - panMitte) <= schwelleHz) { return a; }
    const double breite = panHochHz - panTiefHz;
    a.tiefHz    = kachelMitte - breite * 0.5;
    a.hochHz    = kachelMitte + breite * 0.5;
    a.geaendert = true;
    return a;
}

QByteArray buildTxAudioPacket(quint32 streamId,
                              const float* stereoInterleaved,
                              int frames,
                              quint8& zaehler)
{
    if (streamId == 0 || !stereoInterleaved || frames <= 0) {
        return QByteArray();
    }

    const int payloadBytes = frames * 2 * static_cast<int>(sizeof(float));
    const int packetWords  = (payloadBytes / 4) + kTxHeaderWords;
    QByteArray paket(packetWords * 4, '\0');
    quint32* w = reinterpret_cast<quint32*>(paket.data());

    quint32 kopf = 0;
    kopf |= (0x1u << 28);                     // Pakettyp: IFDataWithStream
    kopf |= (1u << 27);                       // C = 1 (Klassenkennung da)
    // T = 0 (Bit 26): kein Nachspann
    kopf |= (0x3u << 22);                     // TSI = 3 (Other)
    kopf |= (0x1u << 20);                     // TSF = 1 (SampleCount)
    kopf |= (static_cast<quint32>(zaehler & 0xF) << 16);
    kopf |= static_cast<quint32>(packetWords & 0xFFFF);
    w[0] = qToBigEndian(kopf);

    w[1] = qToBigEndian(streamId);
    w[2] = qToBigEndian(kFlexOui);
    w[3] = qToBigEndian((static_cast<quint32>(kInfoClassSl) << 16)
                        | kPacketClassIfNarrow);
    w[4] = 0;   // Zeitstempel ganzzahlig
    w[5] = 0;   // Zeitstempel Bruch, hoch
    w[6] = 0;   // Zeitstempel Bruch, tief

    quint32* rumpf = w + kTxHeaderWords;
    for (int i = 0; i < frames * 2; ++i) {
        quint32 roh = 0;
        std::memcpy(&roh, &stereoInterleaved[i], sizeof(quint32));
        rumpf[i] = qToBigEndian(roh);
    }

    zaehler = static_cast<quint8>((zaehler + 1) & 0xF);
    return paket;
}

int fehlendeNachZaehler(quint8 vorher, quint8 jetzt)
{
    // Erwartet waere vorher+1; alles darueber ist die Luecke.
    return (int(jetzt) - int(vorher) - 1) & 0xF;
}

}  // namespace FlexVita

// ─── FlexFftGrowthGuard ──────────────────────────────────────────────
// From AetherSDR VitaBinCoverage.h:103-127 [@d58e2b8a].

FlexFftGrowthAction FlexFftGrowthGuard::observe(bool zeroFilledGrowth,
                                                int totalBins)
{
    if (!zeroFilledGrowth || totalBins <= 0) {
        reset();
        return FlexFftGrowthAction::Accept;
    }
    if (totalBins != m_rejectedTotalBins) {
        m_rejectedTotalBins = totalBins;
        m_consecutiveRejected = 1;
    } else {
        ++m_consecutiveRejected;
    }
    return m_consecutiveRejected <= kRejectedFramesBeforeFloorFallback
        ? FlexFftGrowthAction::Reject
        : FlexFftGrowthAction::EmitWithFloorSuffix;
}

void FlexFftGrowthGuard::reset()
{
    m_rejectedTotalBins = 0;
    m_consecutiveRejected = 0;
}

// ─── FlexBinCoverage ─────────────────────────────────────────────────
// From AetherSDR VitaBinCoverage.h:52-86 [@d58e2b8a].

void FlexBinCoverage::reset(int totalValues)
{
    m_received.fill(0, std::max(0, totalValues));
    m_unique = 0;
}

bool FlexBinCoverage::markRange(int firstValue, int count)
{
    if (firstValue < 0 || count <= 0
        || firstValue > m_received.size() - count) {
        return false;
    }
    bool neu = false;
    for (int i = firstValue; i < firstValue + count; ++i) {
        if (m_received[i] == 0) {
            m_received[i] = 1;
            ++m_unique;
            neu = true;
        }
    }
    return neu;
}

bool FlexBinCoverage::isComplete() const
{
    return !m_received.isEmpty() && m_unique == m_received.size();
}

// ─── FlexFftAssembler ────────────────────────────────────────────────
// From AetherSDR PanadapterStream::decodeFFT:915-940 [@d58e2b8a].

std::optional<FlexFftAssembler::Frame>
FlexFftAssembler::feed(const QByteArray& datagram)
{
    const FlexVita::Header h = FlexVita::parseHeader(datagram);
    if (!h.valid
        || h.packetClass != static_cast<quint16>(FlexVitaClass::PanadapterFft)) {
        return std::nullopt;
    }
    const FlexVita::FftSubHeader s = FlexVita::parseFftSubHeader(datagram);
    if (!s.valid) {
        return std::nullopt;
    }

    const int dataOffset = FlexVita::kHeaderBytes + FlexVita::kFftSubBytes;
    const int available  = datagram.size() - dataOffset;
    // Hier NICHT nach Datagrammlaenge zaehlen: die vier Null-Byte am
    // Ende sind Fuellung, und 0 ist im Pixelcode Vollausschlag. Der
    // Unterkopf sagt, wie viele Bins es sind; `boundedPayloadValueCount`
    // kappt nur ein zu kurz geratenes Datagramm.
    const int binsToRead = FlexVita::boundedPayloadValueCount(
        s.numBins, s.binSize, available);
    if (binsToRead <= 0) {
        return std::nullopt;
    }

    Partial& p = m_partial[h.streamId];

    // Nachzuegler eines schon abgeloesten Rahmens faellt weg, statt den
    // laufenden Rahmen zu verwerfen (FlexVita::istNachzuegler).
    if (p.totalBins > 0
        && FlexVita::istNachzuegler(s.frameIndex, p.frameIndex)) {
        ++m_packetsLate;
        return std::nullopt;
    }

    const bool neuerRahmen =
        s.frameIndex != p.frameIndex || s.totalBins != p.totalBins;
    if (neuerRahmen) {
        if (p.totalBins > 0 && !p.coverage.isComplete()) {
            ++m_framesRestarted;
        }
        p.frameIndex = s.frameIndex;
        p.totalBins  = s.totalBins;
        p.buf.fill(0, s.totalBins);
        p.coverage.reset(s.totalBins);
        ++m_framesStarted;
    }

    // Grenzen zuerst — danach wird geschrieben.
    if (static_cast<int>(s.startBin) + binsToRead > p.buf.size()) {
        return std::nullopt;
    }
    if (p.coverage.isComplete()) {
        return std::nullopt;   // schon abgeliefert
    }
    if (!p.coverage.markRange(s.startBin, binsToRead)) {
        return std::nullopt;   // nur Wiederholung, kein neuer Bin
    }

    const uchar* bin = bytes(datagram) + dataOffset;
    for (int i = 0; i < binsToRead; ++i) {
        p.buf[s.startBin + i] = qFromBigEndian<quint16>(bin + i * 2);
    }

    if (!p.coverage.isComplete()) {
        return std::nullopt;
    }

    ++m_framesCompleted;
    Frame f;
    f.streamId   = h.streamId;
    f.frameIndex = p.frameIndex;
    f.bins       = p.buf;
    return f;
}

// ─── FlexTileAssembler ───────────────────────────────────────────────
// From AetherSDR PanadapterStream::decodeWaterfallTile:1060-1104
// [@d58e2b8a].

std::optional<FlexTileAssembler::Row>
FlexTileAssembler::feed(const QByteArray& datagram)
{
    const FlexVita::Header h = FlexVita::parseHeader(datagram);
    if (!h.valid
        || h.packetClass != static_cast<quint16>(FlexVitaClass::WaterfallTile)) {
        return std::nullopt;
    }
    const FlexVita::TileSubHeader s = FlexVita::parseTileSubHeader(datagram);
    if (!s.valid) {
        return std::nullopt;
    }

    const int dataOffset = FlexVita::kHeaderBytes + FlexVita::kTileSubBytes;
    const int available  = datagram.size() - dataOffset;

    Partial& p = m_partial[h.streamId];

    // Neuer Rahmen bei Wechsel von `timecode` ODER `totalBinsInFrame`.
    // Die zweite Bedingung ist kein Schmuck: ohne sie laesst ein Paket,
    // das einen Zeitcode mit aufgeblaehtem `totalBinsInFrame`
    // wiederverwendet, den Puffer zu klein — und der Schreiblauf unten
    // ginge mit fremdgewaehlten Bytes darueber hinaus
    // (GHSA-7gvg-x594-pprq).
    //
    // Davor: der Nachzuegler einer schon abgeloesten Zeile faellt weg.
    // Der Zeitcode zaehlt je Zeile um eins, wie der Rahmenzaehler der
    // FFT (AetherSDR adc4e4a9f: 1410 von 1410 Schritten an einer
    // FLEX-8600).
    if (p.totalBins > 0
        && FlexVita::istNachzuegler(s.timecode, p.timecode)) {
        ++m_packetsLate;
        return std::nullopt;
    }
    if (s.timecode != p.timecode
        || static_cast<int>(s.totalBinsInFrame) != p.totalBins) {
        if (p.totalBins > 0 && !p.coverage.isComplete()) {
            ++m_rowsRestarted;
        }
        p.timecode        = s.timecode;
        p.totalBins       = s.totalBinsInFrame;
        p.lowFreqMhz      = s.lowFreqMhz;
        p.binBandwidthMhz = s.binBandwidthMhz;
        p.autoBlackLevel  = s.autoBlackLevel;
        p.buf.fill(0, s.totalBinsInFrame);
        p.coverage.reset(s.totalBinsInFrame);
        ++m_rowsStarted;
    }

    // Nur die erste Zeile; `tileHeight` ist gemessen immer 1.
    const int declared = std::min(static_cast<int>(s.tileWidth),
                                  static_cast<int>(s.totalBinsInFrame)
                                      - static_cast<int>(s.firstBinIndex));
    const int toRead = FlexVita::boundedPayloadValueCount(
        declared, static_cast<int>(sizeof(quint16)), available);
    if (toRead <= 0) {
        return std::nullopt;
    }

    // Tiefenstaffelung: selbst mit der Rahmenbedingung oben wird der
    // obere Schreibindex noch einmal gegen den Puffer geprueft — gegen
    // jeden kuenftigen Umbau, der die Zusage
    // `buf.size() == totalBins` bricht (GHSA-7gvg-x594-pprq).
    if (static_cast<int>(s.firstBinIndex) + toRead > p.buf.size()) {
        return std::nullopt;
    }
    if (p.coverage.isComplete()) {
        return std::nullopt;
    }
    if (!p.coverage.markRange(s.firstBinIndex, toRead)) {
        return std::nullopt;
    }

    const uchar* tile = bytes(datagram) + dataOffset;
    for (int i = 0; i < toRead; ++i) {
        p.buf[s.firstBinIndex + i] = qFromBigEndian<quint16>(tile + i * 2);
    }

    if (!p.coverage.isComplete()) {
        return std::nullopt;
    }

    ++m_rowsCompleted;
    Row r;
    r.streamId       = h.streamId;
    r.timecode       = p.timecode;
    r.lowFreqMhz     = p.lowFreqMhz;
    r.highFreqMhz    = p.lowFreqMhz + p.binBandwidthMhz * p.totalBins;
    r.autoBlackLevel = p.autoBlackLevel;
    r.values         = p.buf;
    return r;
}

}  // namespace Longpath
