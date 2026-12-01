// =================================================================
// tests/tst_flex_vita_reader.cpp  (Longpath)
// =================================================================
//
// Der VITA-49-Leser gegen ECHTE Bytes einer FLEX-8400, aufgezeichnet am
// 2026-10-18 (172.30.30.12, SmartSDR 4.3.16.42034, API 1.4.0.0).
//
// Köpfe und Unterköpfe stehen vollständig in `flex_vita_golden.h` und
// sind gelesener Draht. Wo ein Fall einen ganzen Rahmen braucht, wird
// er aus diesen echten Köpfen und aufgefüllten Werten gebaut — das
// steht beim Fall dran.
//
// Satzbau und Messprotokoll: docs/protocols/flex-vita49-gemessen.md
//
// =================================================================
// Modification history (Longpath):
//   2026-10-18 — Original for Longpath by Martin Fischer, AI-assisted
//                 via Anthropic Claude (Cowork).
// =================================================================

// no-port-check: Longpath-original test file. Die Byte-Folgen sind
// gelesener Draht, kein portierter Code.

#include <QtTest>

#include <algorithm>

#include <QPair>

#include "models/RadioModel.h"

#include <QByteArray>

#include "core/FlexVitaReader.h"
#include "flex_vita_golden.h"

using namespace Longpath;
namespace G = LongpathTest::FlexVitaGolden;

namespace {

QByteArray roh(const char* hex)
{
    return QByteArray::fromHex(QByteArray(hex));
}

// Ein FFT-Paket aus echtem Kopf + echtem Nutzlastanfang, danach
// aufgefüllt, plus die vier Füllbytes, die die Maschine wirklich
// anhängt.
QByteArray fftPaket(const char* kopfHex, const char* ersteBinsHex,
                    int numBins, quint16 fuellwert)
{
    QByteArray p = roh(kopfHex);
    Q_ASSERT(p.size() == FlexVita::kHeaderBytes + FlexVita::kFftSubBytes);
    const QByteArray erste = roh(ersteBinsHex);
    p.append(erste);
    const int schonDa = erste.size() / 2;
    for (int i = schonDa; i < numBins; ++i) {
        p.append(static_cast<char>((fuellwert >> 8) & 0xFF));
        p.append(static_cast<char>(fuellwert & 0xFF));
    }
    p.append(QByteArray(4, '\0'));   // die echte Füllung
    return p;
}

// Ein Messwertpaket (Klasse 0x8002).
//
// ACHTUNG, und das gehoert in den Prueflauf: der KOPF ist hier
// NACHGEBAUT, nicht mitgeschnitten. Die Messreihe vom 2026-10-21 hat
// Zahlen und Aufbau des Rumpfs festgehalten (653 Pakete, Rumpf immer
// durch 4 teilbar), aber kein vollstaendiges Datagramm. Geprueft wird
// also der RUMPF gegen gemessene Werte; der Kopf stammt aus dem
// FFT-Mitschnitt, mit der Paketklasse auf 0x8002 gesetzt.
QByteArray messwertPaket(const QVector<QPair<quint16, qint16>>& paare)
{
    QByteArray p = roh(LongpathTest::FlexVitaGolden::kFftKopfA)
                       .left(FlexVita::kHeaderBytes);
    // Byte 14/15: die Paketklasse (siehe FlexVitaReader.cpp:66).
    p[14] = static_cast<char>(0x80);
    p[15] = static_cast<char>(0x02);
    for (const auto& pa : paare) {
        p.append(static_cast<char>((pa.first >> 8) & 0xFF));
        p.append(static_cast<char>(pa.first & 0xFF));
        const quint16 roh16 = static_cast<quint16>(pa.second);
        p.append(static_cast<char>((roh16 >> 8) & 0xFF));
        p.append(static_cast<char>(roh16 & 0xFF));
    }
    return p;
}

QByteArray kachelPaket(const char* kopfHex, const char* ersteWerteHex,
                       int breite, quint16 fuellwert)
{
    QByteArray p = roh(kopfHex);
    Q_ASSERT(p.size() == FlexVita::kHeaderBytes + FlexVita::kTileSubBytes);
    const QByteArray erste = ersteWerteHex ? roh(ersteWerteHex) : QByteArray();
    p.append(erste);
    for (int i = erste.size() / 2; i < breite; ++i) {
        p.append(static_cast<char>((fuellwert >> 8) & 0xFF));
        p.append(static_cast<char>(fuellwert & 0xFF));
    }
    p.append(QByteArray(4, '\0'));
    return p;
}

}  // namespace

class TestFlexVitaReader : public QObject
{
    Q_OBJECT

private slots:
    // ─── Der Kopf ───────────────────────────────────────────────────

    void echterKopfWirdGelesen()
    {
        const FlexVita::Header h = FlexVita::parseHeader(roh(G::kFftKopfA));
        QVERIFY(h.valid);
        QCOMPARE(h.packetType, quint8(3));          // ExtDataWithStream
        QVERIFY(h.classIdPresent);
        QCOMPARE(h.counter, quint8(12));            // der Rollzähler
        QCOMPARE(h.streamId, 0x40000000u);          // = die Panadapter-Kennung
        QCOMPARE(h.infoClass, quint16(0x534C));     // „SL"
        QCOMPARE(h.packetClass,
                 static_cast<quint16>(FlexVitaClass::PanadapterFft));

        // Das T-Bit ist 0 — die vier Null-Byte am Ende sind also KEIN
        // angekündigter Anhang, sondern Füllung.
        QVERIFY(!h.trailerPresent);

        // Größe in Worten × 4 = die echte Paketgröße.
        QCOMPARE(h.sizeBytes, 1384);
    }

    void derWasserfallkopfTraegtSeineEigeneKennung()
    {
        const FlexVita::Header h = FlexVita::parseHeader(roh(G::kKachelKopf0));
        QVERIFY(h.valid);
        QCOMPARE(h.streamId, 0x42000000u);
        QCOMPARE(h.packetClass,
                 static_cast<quint16>(FlexVitaClass::WaterfallTile));
        QVERIFY(!h.trailerPresent);
    }

    void derTonkopfTraegtDieKennungAusStreamCreate()
    {
        const FlexVita::Header h = FlexVita::parseHeader(roh(G::kTonKopf));
        QVERIFY(h.valid);
        // `stream create type=remote_audio_rx` antwortete mit „4000008".
        QCOMPARE(h.streamId, 0x04000008u);
        QCOMPARE(h.packetClass,
                 static_cast<quint16>(FlexVitaClass::NarrowAudio));
        QCOMPARE(h.sizeBytes, 1052);
        QVERIFY(!h.trailerPresent);
    }

    void fremderVerkehrWirdVerworfen()
    {
        QVERIFY(!FlexVita::parseHeader(QByteArray()).valid);
        QVERIFY(!FlexVita::parseHeader(QByteArray(27, '\0')).valid);

        // Richtige Länge, falsche OUI.
        QByteArray falsch = roh(G::kFftKopfA);
        falsch[9] = char(0x99);
        QVERIFY(!FlexVita::parseHeader(falsch).valid);

        // Richtige OUI, falsche Info-Klasse.
        QByteArray falsch2 = roh(G::kFftKopfA);
        falsch2[12] = char(0x00);
        QVERIFY(!FlexVita::parseHeader(falsch2).valid);
    }

    // ─── Der FFT-Unterkopf ──────────────────────────────────────────

    void fftUnterkopfBeiderHaelften()
    {
        const FlexVita::FftSubHeader a =
            FlexVita::parseFftSubHeader(roh(G::kFftKopfA));
        QVERIFY(a.valid);
        QCOMPARE(a.startBin, quint16(0));
        QCOMPARE(a.numBins, quint16(670));
        QCOMPARE(a.binSize, quint16(2));        // uint16
        QCOMPARE(a.totalBins, quint16(1024));   // = xpixels
        QCOMPARE(a.frameIndex, 6u);

        const FlexVita::FftSubHeader b =
            FlexVita::parseFftSubHeader(roh(G::kFftKopfB));
        QVERIFY(b.valid);
        QCOMPARE(b.startBin, quint16(670));     // genau hinter A
        QCOMPARE(b.numBins, quint16(354));
        QCOMPARE(b.totalBins, quint16(1024));
        QCOMPARE(b.frameIndex, 6u);             // derselbe Rahmen

        // Die Rechnung, die im Mitschnitt 459 Mal aufging.
        QCOMPARE(int(a.numBins) + int(b.numBins), int(a.totalBins));
    }

    void unbrauchbarerUnterkopfWirdVerworfen()
    {
        QByteArray p = roh(G::kFftKopfA);
        // numBins = 0
        p[30] = 0; p[31] = 0;
        QVERIFY(!FlexVita::parseFftSubHeader(p).valid);

        // binSize = 4: dieser Leser kann nur uint16, und raten wäre
        // schlimmer als ablehnen.
        QByteArray q = roh(G::kFftKopfA);
        q[32] = 0; q[33] = 4;
        QVERIFY(!FlexVita::parseFftSubHeader(q).valid);
    }

    // ─── Der FFT-Rahmenbau ──────────────────────────────────────────

    void zweiHaelftenMachenEinenRahmen()
    {
        // Echte Köpfe, echter Nutzlastanfang, Rest aufgefüllt.
        const QByteArray a = fftPaket(G::kFftKopfA, G::kFftBinsA16, 670, 100);
        const QByteArray b = fftPaket(G::kFftKopfB, "", 354, 200);

        FlexFftAssembler asm1;
        QVERIFY(!asm1.feed(a).has_value());      // halb ist nicht fertig
        QCOMPARE(asm1.framesCompleted(), 0);

        const auto rahmen = asm1.feed(b);
        QVERIFY(rahmen.has_value());
        QCOMPARE(asm1.framesCompleted(), 1);
        QCOMPARE(asm1.framesStarted(), 1);
        QCOMPARE(asm1.framesRestarted(), 0);

        QCOMPARE(rahmen->streamId, 0x40000000u);
        QCOMPARE(rahmen->frameIndex, 6u);
        QCOMPARE(rahmen->bins.size(), 1024);

        // Die ersten acht Bins sind die ECHTEN Werte vom Draht.
        for (int i = 0; i < 8; ++i) {
            QCOMPARE(rahmen->bins.at(i), quint16(15));
        }
        // Und die zweite Hälfte sitzt an der richtigen Stelle.
        QCOMPARE(rahmen->bins.at(670), quint16(200));
        QCOMPARE(rahmen->bins.at(1023), quint16(200));
    }

    void dieVierFuellbyteWerdenNichtMitgezaehlt()
    {
        // Die Falle: wer die Anzahl aus der Datagrammlänge ableitet,
        // liest zwei Bins zu viel — beide 0, und 0 ist im Pixelcode
        // Vollausschlag. Hier trägt das Paket 4 Füllbytes; der Rahmen
        // muss trotzdem genau totalBins Werte haben, und der letzte
        // Wert darf nicht 0 sein.
        const QByteArray a = fftPaket(G::kFftKopfA, G::kFftBinsA16, 670, 100);
        QByteArray b = fftPaket(G::kFftKopfB, "", 354, 777);
        QCOMPARE(a.size(), 1384);   // genau die echte Größe
        QCOMPARE(b.size(), 752);

        FlexFftAssembler asm1;
        asm1.feed(a);
        const auto r = asm1.feed(b);
        QVERIFY(r.has_value());
        QCOMPARE(r->bins.size(), 1024);
        QCOMPARE(r->bins.at(1023), quint16(777));   // nicht 0
        QVERIFY(!r->bins.contains(quint16(0)));
    }

    void einZuKurzesDatagrammWirdGekappt()
    {
        // Der Unterkopf kündigt 670 Bins an, das Datagramm trägt 100.
        // Dann darf der fehlende Schwanz weder gelesen noch als
        // vorhanden vermerkt werden — der Rahmen bleibt unfertig.
        QByteArray kurz = roh(G::kFftKopfA);
        kurz.append(QByteArray(200, '\x11'));   // 100 Bins

        FlexFftAssembler asm1;
        QVERIFY(!asm1.feed(kurz).has_value());
        QCOMPARE(asm1.framesCompleted(), 0);

        // Der Rest desselben Rahmens kommt nicht — also bleibt es dabei.
        const QByteArray b = fftPaket(G::kFftKopfB, "", 354, 5);
        QVERIFY(!asm1.feed(b).has_value());
        QCOMPARE(asm1.framesCompleted(), 0);
    }

    void eineWiederholungMachtKeinenRahmen()
    {
        const QByteArray a = fftPaket(G::kFftKopfA, G::kFftBinsA16, 670, 100);
        FlexFftAssembler asm1;
        QVERIFY(!asm1.feed(a).has_value());
        QVERIFY(!asm1.feed(a).has_value());   // dieselben Bins nochmal
        QVERIFY(!asm1.feed(a).has_value());
        QCOMPARE(asm1.framesCompleted(), 0);
        // Paketzahlen können Vollständigkeit nicht belegen — genau
        // dafür ist die Lückenverfolgung da.
        QCOMPARE(asm1.framesStarted(), 1);
    }

    void einNeuerRahmenindexFaengtVonVorneAn()
    {
        const QByteArray a = fftPaket(G::kFftKopfA, G::kFftBinsA16, 670, 100);
        QByteArray a2 = a;
        a2[39] = char(7);   // frameIndex 6 -> 7

        FlexFftAssembler asm1;
        asm1.feed(a);
        QVERIFY(!asm1.feed(a2).has_value());
        QCOMPARE(asm1.framesStarted(), 2);
        QCOMPARE(asm1.framesRestarted(), 1);   // der erste war unfertig
    }

    // ─── Nachzuegler (AetherSDR adc4e4a9f, #6886) ───────────────────

    void einNachzueglerVerwirftDenLaufendenRahmenNicht()
    {
        // Rahmen 7 ist halb da, dann kommt verspaetet die zweite Haelfte
        // von Rahmen 6. Frueher begann der Zusammenbau mit ihr von vorn,
        // und Rahmen 7 war verloren.
        QByteArray a7 = fftPaket(G::kFftKopfA, G::kFftBinsA16, 670, 100);
        a7[39] = char(7);
        const QByteArray b6 = fftPaket(G::kFftKopfB, "", 354, 200);
        QByteArray b7 = b6;
        b7[39] = char(7);

        FlexFftAssembler asm1;
        QVERIFY(!asm1.feed(a7).has_value());
        QVERIFY(!asm1.feed(b6).has_value());     // Nachzuegler
        QCOMPARE(asm1.packetsLate(), 1);
        QCOMPARE(asm1.framesStarted(), 1);
        QCOMPARE(asm1.framesRestarted(), 0);

        const auto rahmen = asm1.feed(b7);
        QVERIFY(rahmen.has_value());             // Rahmen 7 kommt ganz an
        QCOMPARE(rahmen->frameIndex, 7u);
        QCOMPARE(rahmen->bins.at(0), quint16(15));
        QCOMPARE(rahmen->bins.at(1023), quint16(200));
    }

    void einWeitZurueckliegenderZaehlerIstEinNeuerRahmen()
    {
        // Mehr als acht zurueck ist kein Nachzuegler, sondern ein
        // Zaehler, der neu begonnen hat — sonst bliebe das Bild stehen.
        QByteArray a100 = fftPaket(G::kFftKopfA, G::kFftBinsA16, 670, 100);
        a100[39] = char(100);
        const QByteArray a6 = fftPaket(G::kFftKopfA, G::kFftBinsA16, 670, 100);

        FlexFftAssembler asm1;
        asm1.feed(a100);
        QVERIFY(!asm1.feed(a6).has_value());
        QCOMPARE(asm1.packetsLate(), 0);
        QCOMPARE(asm1.framesStarted(), 2);
    }

    void derNachzueglerGiltUeberDenUeberlaufHinweg()
    {
        QVERIFY(FlexVita::istNachzuegler(6, 7));
        QVERIFY(FlexVita::istNachzuegler(0xFFFFFFFFu, 0));   // 2^32-1 vor 0
        QVERIFY(!FlexVita::istNachzuegler(0, 0xFFFFFFFFu));  // 0 folgt darauf
        QVERIFY(!FlexVita::istNachzuegler(7, 7));
        QVERIFY(!FlexVita::istNachzuegler(8, 7));
        QVERIFY(FlexVita::istNachzuegler(92, 100));
        QVERIFY(!FlexVita::istNachzuegler(91, 100));
    }

    void dasErstePaketIstNieEinNachzuegler()
    {
        // Ein frischer Zusammenbauer steht auf Zaehler 0; ein erstes
        // Paket mit 0xFFFFFFFE laege rechnerisch "zwei zurueck".
        QByteArray a = fftPaket(G::kFftKopfA, G::kFftBinsA16, 670, 100);
        a[36] = char(0xFF); a[37] = char(0xFF);
        a[38] = char(0xFF); a[39] = char(0xFE);
        FlexFftAssembler asm1;
        asm1.feed(a);
        QCOMPARE(asm1.packetsLate(), 0);
        QCOMPARE(asm1.framesStarted(), 1);
    }

    void eineVerspaeteteKachelVerwirftDieLaufendeZeileNicht()
    {
        const char* koepfe[4] = {G::kKachelKopf0, G::kKachelKopf1,
                                 G::kKachelKopf2, G::kKachelKopf3};
        const int breiten[4] = {658, 658, 658, 486};

        FlexTileAssembler asm1;
        // Zeile 5 (Zeitcode 4 -> 5) beginnt ...
        QByteArray k0 = kachelPaket(koepfe[0], G::kKachelWerte0_16, 658, 11000);
        k0[28 + 27] = char(5);
        QVERIFY(!asm1.feed(k0).has_value());
        // ... dann kommt verspaetet eine Kachel der Zeile 4.
        QVERIFY(!asm1.feed(kachelPaket(koepfe[3], nullptr, 486, 9)).has_value());
        QCOMPARE(asm1.packetsLate(), 1);
        QCOMPARE(asm1.rowsRestarted(), 0);

        std::optional<FlexTileAssembler::Row> zeile;
        for (int i = 1; i < 4; ++i) {
            QByteArray k = kachelPaket(koepfe[i], nullptr, breiten[i],
                                       quint16(11000 + i));
            k[28 + 27] = char(5);
            zeile = asm1.feed(k);
        }
        QVERIFY(zeile.has_value());
        QCOMPARE(zeile->timecode, 5u);
        QCOMPARE(zeile->values.at(1974), quint16(11003));
        QCOMPARE(asm1.rowsCompleted(), 1);
    }

    void zweiStroemeStoerenSichNicht()
    {
        const QByteArray a = fftPaket(G::kFftKopfA, G::kFftBinsA16, 670, 100);
        QByteArray a_anderer = a;
        a_anderer[4] = char(0x41);   // StreamID 0x40000000 -> 0x41000000
        QByteArray b = fftPaket(G::kFftKopfB, "", 354, 200);
        QByteArray b_anderer = b;
        b_anderer[4] = char(0x41);

        FlexFftAssembler asm1;
        asm1.feed(a);
        asm1.feed(a_anderer);
        QVERIFY(asm1.feed(b_anderer).has_value());   // der andere ist fertig
        QCOMPARE(asm1.framesCompleted(), 1);
        const auto r = asm1.feed(b);
        QVERIFY(r.has_value());
        QCOMPARE(r->streamId, 0x40000000u);
        QCOMPARE(asm1.framesCompleted(), 2);
    }

    // ─── Der Kachel-Unterkopf ───────────────────────────────────────

    void kachelUnterkopfUndFestkommaFrequenzen()
    {
        const FlexVita::TileSubHeader s =
            FlexVita::parseTileSubHeader(roh(G::kKachelKopf0));
        QVERIFY(s.valid);
        QCOMPARE(s.tileWidth, quint16(658));
        QCOMPARE(s.tileHeight, quint16(1));        // eine Zeile je Kachel
        QCOMPARE(s.timecode, 4u);
        QCOMPARE(s.autoBlackLevel, 7969u);         // Schwarzpunkt, kein Pegel
        QCOMPARE(s.totalBinsInFrame, quint16(2460));
        QCOMPARE(s.firstBinIndex, quint16(0));

        // Festkomma, Hz × 2²⁰ — NICHT Hz.
        QCOMPARE(s.frameLowFreqRaw, Q_INT64_C(14542897152000));
        QCOMPARE(s.binBandwidthRaw, Q_INT64_C(196608000));
        QVERIFY(qAbs(s.lowFreqMhz - 13.869188) < 1e-6);
        QVERIFY(qAbs(s.binBandwidthMhz - 0.0001875) < 1e-9);

        // Was ein naiver Leser bekäme: 14,5 Terahertz.
        QVERIFY(double(s.frameLowFreqRaw) / 1e6 > 14e6);
    }

    void dieVierKachelnEinerZeileGehenAuf()
    {
        const char* koepfe[4] = {G::kKachelKopf0, G::kKachelKopf1,
                                 G::kKachelKopf2, G::kKachelKopf3};
        const quint16 breiten[4] = {658, 658, 658, 486};
        const quint16 ersteBins[4] = {0, 658, 1316, 1974};

        int summe = 0;
        for (int i = 0; i < 4; ++i) {
            const FlexVita::TileSubHeader s =
                FlexVita::parseTileSubHeader(roh(koepfe[i]));
            QVERIFY(s.valid);
            QCOMPARE(s.tileWidth, breiten[i]);
            QCOMPARE(s.firstBinIndex, ersteBins[i]);
            QCOMPARE(s.totalBinsInFrame, quint16(2460));
            QCOMPARE(s.timecode, 4u);     // alle dieselbe Zeile
            summe += s.tileWidth;
        }
        QCOMPARE(summe, 2460);            // 658·3 + 486
    }

    // ─── Der Kachel-Zeilenbau ───────────────────────────────────────

    void vierKachelnMachenEineZeile()
    {
        const char* koepfe[4] = {G::kKachelKopf0, G::kKachelKopf1,
                                 G::kKachelKopf2, G::kKachelKopf3};
        const int breiten[4] = {658, 658, 658, 486};

        FlexTileAssembler asm1;
        std::optional<FlexTileAssembler::Row> zeile;
        for (int i = 0; i < 4; ++i) {
            zeile = asm1.feed(kachelPaket(
                koepfe[i], i == 0 ? G::kKachelWerte0_16 : nullptr,
                breiten[i], quint16(11000 + i)));
            if (i < 3) {
                QVERIFY(!zeile.has_value());
            }
        }
        QVERIFY(zeile.has_value());
        QCOMPARE(asm1.rowsCompleted(), 1);
        QCOMPARE(asm1.rowsRestarted(), 0);

        QCOMPARE(zeile->streamId, 0x42000000u);
        QCOMPARE(zeile->timecode, 4u);
        QCOMPARE(zeile->values.size(), 2460);
        QCOMPARE(zeile->autoBlackLevel, 7969u);

        // Die ersten acht Werte sind die ECHTEN vom Draht.
        const quint16 echt[8] = {11438, 11342, 11470, 11638,
                                 11598, 11534, 11446, 11286};
        for (int i = 0; i < 8; ++i) {
            QCOMPARE(zeile->values.at(i), echt[i]);
        }
        // Und jede Kachel sitzt an ihrer Stelle.
        QCOMPARE(zeile->values.at(658), quint16(11001));
        QCOMPARE(zeile->values.at(1316), quint16(11002));
        QCOMPARE(zeile->values.at(1974), quint16(11003));

        // Oberkante = Unterkante + Binbreite × Gesamtzahl.
        QVERIFY(qAbs(zeile->lowFreqMhz - 13.869188) < 1e-6);
        QVERIFY(qAbs(zeile->highFreqMhz - (13.869188 + 0.0001875 * 2460)) < 1e-5);
    }

    void einAufgeblaehtesTotalBinsFaengtNeuAnStattUeberZuSchreiben()
    {
        // Ohne die zweite Rücksetzbedingung (totalBinsInFrame) liesse
        // ein Paket, das denselben Zeitcode mit grösserem
        // totalBinsInFrame wiederverwendet, den Puffer zu klein — und
        // der Schreiblauf ginge darüber hinaus (GHSA-7gvg-x594-pprq).
        FlexTileAssembler asm1;
        asm1.feed(kachelPaket(G::kKachelKopf0, G::kKachelWerte0_16, 658, 11000));
        QCOMPARE(asm1.rowsStarted(), 1);

        QByteArray aufgeblaeht =
            kachelPaket(G::kKachelKopf1, nullptr, 658, 12000);
        // totalBinsInFrame 2460 -> 60000, Zeitcode bleibt 4
        aufgeblaeht[28 + 32] = char(0xEA);
        aufgeblaeht[28 + 33] = char(0x60);
        QVERIFY(!asm1.feed(aufgeblaeht).has_value());
        QCOMPARE(asm1.rowsStarted(), 2);        // neuer Rahmen
        QCOMPARE(asm1.rowsRestarted(), 1);      // der alte war unfertig
        QCOMPARE(asm1.rowsCompleted(), 0);      // und nichts überschrieben
    }

    void eineKachelAusserhalbDesRahmensWirdVerworfen()
    {
        FlexTileAssembler asm1;
        QByteArray draussen =
            kachelPaket(G::kKachelKopf0, nullptr, 658, 11000);
        // firstBinIndex 0 -> 2400; 2400 + 658 > 2460
        draussen[28 + 34] = char(0x09);
        draussen[28 + 35] = char(0x60);
        QVERIFY(!asm1.feed(draussen).has_value());
        QCOMPARE(asm1.rowsCompleted(), 0);
    }

    // ─── Die Pegel ──────────────────────────────────────────────────

    void binZuDbmIstGegenZweiProbenBelegt()
    {
        // Probe aus dem Messlauf: dieselbe Station, zwei Spannen.
        // Verschiedene Rohwerte, dieselbe Leistung.
        const float a = FlexVita::binToDbm(770, -130.0, -40.0, 1000);
        const float b = FlexVita::binToDbm(594, -150.0, -50.0, 1000);
        QVERIFY2(qAbs(a - b) < 0.2f,
                 qPrintable(QStringLiteral("a=%1 b=%2").arg(a).arg(b)));
        QVERIFY(a < -108.0f && a > -111.0f);   // ~-109,4 dBm

        // Und derselbe Anteil bei anderer Höhe.
        const float c = FlexVita::binToDbm(539, -130.0, -40.0, 700);
        QVERIFY(qAbs(c - a) < 0.3f);
    }

    void dieEndenUndDieKlammerung()
    {
        // 0 = oben = max_dbm.
        QCOMPARE(FlexVita::binToDbm(0, -130.0, -40.0, 1000), -40.0f);
        // yPixels-1 = unten = min_dbm.
        QCOMPARE(FlexVita::binToDbm(999, -130.0, -40.0, 1000), -130.0f);
        // Werte AB yPixels sind am Boden abgeschnittene Messpunkte —
        // kein Hinweis auf eine höhere Skala.
        QCOMPARE(FlexVita::binToDbm(5000, -130.0, -40.0, 1000), -130.0f);
        // Unsinnige Spanne ⇒ der Boden, nicht NaN.
        QCOMPARE(FlexVita::binToDbm(100, -40.0, -40.0, 1000), -40.0f);
    }

    void kachelwerteSindEinFarbmassstabKeineDbm()
    {
        // (qint16)/128, wie die Vorlage. Die echten Werte liegen bei
        // ~11300 -> ~88, und das ist kein Pegel; die Vorlage sagt
        // dasselbe („typical noise floor ~96-106, colour-mapped").
        QCOMPARE(FlexVita::tileColourValue(11438), 11438.0f / 128.0f);
        QVERIFY(FlexVita::tileColourValue(11438) > 85.0f);
        QVERIFY(FlexVita::tileColourValue(11438) < 95.0f);
        // Vorzeichen: als int16 gelesen, nicht als uint16.
        QCOMPARE(FlexVita::tileColourValue(0xFF80), -1.0f);
    }

    // ─── Der Ton ────────────────────────────────────────────────────

    void tonIstFloat32StereoOhneUnterkopf()
    {
        // Echter Kopf + echte erste vier Werte.
        QByteArray p = roh(G::kTonKopf);
        p.append(roh(G::kTonWerte16));
        const QVector<float> s = FlexVita::narrowAudioSamples(p);
        QCOMPARE(s.size(), 4);

        // Die echten Werte vom Draht.
        QVERIFY(qAbs(s.at(0) - 0.324255f) < 1e-5f);
        QVERIFY(qAbs(s.at(1) - (-0.087125f)) < 1e-5f);
        QVERIFY(qAbs(s.at(2) - 0.240545f) < 1e-5f);
        QVERIFY(qAbs(s.at(3) - (-0.180913f)) < 1e-5f);
        // Alle endlich und in [-1,1] — so war der ganze Mitschnitt.
        for (const float v : s) {
            QVERIFY(qIsFinite(v));
            QVERIFY(v >= -1.0f && v <= 1.0f);
        }
    }

    void einVollesTonpaketSind128Rahmen()
    {
        // 1052 Byte = 28 Kopf + 1024 Nutzlast; KEINE Füllung.
        QByteArray p = roh(G::kTonKopf);
        p.append(QByteArray(1024, '\0'));
        QCOMPARE(p.size(), 1052);
        const QVector<float> s = FlexVita::narrowAudioSamples(p);
        QCOMPARE(s.size(), 256);         // 256 Werte
        QCOMPARE(s.size() / 2, 128);     // = 128 Stereorahmen, genau
    }

    void einKopfOhneNutzlastGibtNichts()
    {
        QVERIFY(FlexVita::narrowAudioSamples(roh(G::kTonKopf)).isEmpty());
        QVERIFY(FlexVita::narrowAudioSamples(QByteArray()).isEmpty());
    }

    // ─── Die Kappung bei kurzen Datagrammen ────────────────────────

    void gekappteWerteanzahl()
    {
        QCOMPARE(FlexVita::boundedPayloadValueCount(670, 2, 1340), 670);
        QCOMPARE(FlexVita::boundedPayloadValueCount(670, 2, 200), 100);
        QCOMPARE(FlexVita::boundedPayloadValueCount(670, 2, 1), 0);
        QCOMPARE(FlexVita::boundedPayloadValueCount(0, 2, 1340), 0);
        QCOMPARE(FlexVita::boundedPayloadValueCount(670, 0, 1340), 0);
        // Mehr Bytes als angekündigt: die Ankündigung gewinnt — das ist
        // die Regel, die die vier Füllbytes unschädlich macht.
        QCOMPARE(FlexVita::boundedPayloadValueCount(670, 2, 1344), 670);
    }

    // ─── Die Wache gegen den Breitenwechsel ────────────────────────
    // ACHTUNG: dieser Übergangsrahmen ist auf Martins 8400 NICHT
    // beobachtet worden (dort kam eine Breitenänderung 50 -> 1024, aber
    // kein nullgefüllter Anhang). Geprüft wird hier also mit erfundenen
    // Werten gegen die Vorlage — der einzige Teil dieser Datei, der
    // nicht an echtem Draht hängt.

    void nullgefuellterAnhangWirdErkannt()
    {
        QVector<quint16> bins(1024, 0);
        for (int i = 0; i < 512; ++i) { bins[i] = quint16(500 + i % 7); }
        QVERIFY(FlexVita::hasZeroFilledFftGrowthSuffix(bins, 512));

        // Kein Wachstum ⇒ nein.
        QVERIFY(!FlexVita::hasZeroFilledFftGrowthSuffix(bins, 1024));
        QVERIFY(!FlexVita::hasZeroFilledFftGrowthSuffix(bins, 0));

        // Zu kurzer Anhang (< 16) ⇒ nein.
        QVector<quint16> knapp(520, 0);
        for (int i = 0; i < 512; ++i) { knapp[i] = 500; }
        QVERIFY(!FlexVita::hasZeroFilledFftGrowthSuffix(knapp, 512));

        // Ein echtes übersteuertes Signal (alter Teil voller Nullen)
        // darf NICHT als Platzhalter gelten.
        QVector<quint16> uebersteuert(1024, 0);
        QVERIFY(!FlexVita::hasZeroFilledFftGrowthSuffix(uebersteuert, 512));
    }

    void dieWacheGibtNachDreiAblehnungenNach()
    {
        FlexFftGrowthGuard wache;
        QCOMPARE(wache.observe(false, 1024), FlexFftGrowthAction::Accept);

        for (int i = 0; i < 3; ++i) {
            QCOMPARE(wache.observe(true, 1024), FlexFftGrowthAction::Reject);
        }
        // Ein endlos wiederholter Platzhalter darf den Panadapter nicht
        // ewig auf der alten Breite einfrieren.
        QCOMPARE(wache.observe(true, 1024),
                 FlexFftGrowthAction::EmitWithFloorSuffix);

        // Ein gefüllter Rahmen setzt zurück.
        QCOMPARE(wache.observe(false, 1024), FlexFftGrowthAction::Accept);
        QCOMPARE(wache.consecutiveRejectedFrames(), 0);

        // Eine andere Breite fängt die Zählung neu an.
        QCOMPARE(wache.observe(true, 1024), FlexFftGrowthAction::Reject);
        QCOMPARE(wache.observe(true, 2048), FlexFftGrowthAction::Reject);
        QCOMPARE(wache.consecutiveRejectedFrames(), 1);
    }

    // ─── Die Lückenverfolgung ──────────────────────────────────────

    // Der Faenger fuer den Befund vom 2026-10-21 an Martins
    // FLEX-8400: die Flaeche war durchgehend blau, der Wasserfall
    // durchgehend rot — jeder Messwert am oberen Anschlag.
    //
    // Ursache: ein FFT-Bin ist keine Leistung, sondern eine BILDZEILE.
    // Longpath rechnete mit dem Teiler, den es sich GEWUENSCHT hatte
    // (`ypixels=1000`, mit Code 0 quittiert), waehrend die Maschine
    // im Zustandsschub unveraendert `y_pixels=20` meldete und auch so
    // zeichnete. Zeilen 0..19 gegen einen Teiler von 999 ergeben
    // -40,0 bis -38,3 dBm — bei einer Skala von -130 bis -40 ist das
    // alles dieselbe oberste Bildzeile.
    void falscheHoeheKlebtAllesAnDenOberenAnschlag()
    {
        constexpr double kMin = -130.0;
        constexpr double kMax = -40.0;

        // So, wie die Maschine wirklich zeichnet: 20 Zeilen.
        QVector<quint16> zeilen;
        for (quint16 i = 0; i < 20; ++i) { zeilen.append(i); }

        // Mit der RICHTIGEN Hoehe spannt dieselbe Zeilenfolge die
        // ganze Skala auf — oben -40, unten -130.
        const QVector<float> richtig =
            FlexVita::binsToDbm(zeilen, kMin, kMax, 20);
        QCOMPARE(richtig.first(), float(kMax));
        QCOMPARE(richtig.last(),  float(kMin));

        // Mit der angenommenen Hoehe liegt alles innerhalb von zwei
        // dB unter dem Maximum — ununterscheidbar, und genau das sah
        // der Betreiber.
        const QVector<float> falsch =
            FlexVita::binsToDbm(zeilen, kMin, kMax, 1000);
        for (const float wert : falsch) {
            QVERIFY2(wert > kMax - 2.0,
                     qPrintable(QStringLiteral("unerwartet gespreizt: %1")
                                    .arg(double(wert))));
        }

        // Und der Beleg, dass die beiden Faelle wirklich verschieden
        // sind: die Spreizung unterscheidet sich um mehr als 80 dB.
        const auto spreizung = [](const QVector<float>& v) {
            return double(*std::max_element(v.cbegin(), v.cend())
                          - *std::min_element(v.cbegin(), v.cend()));
        };
        QVERIFY2(spreizung(richtig) - spreizung(falsch) > 80.0,
                 "die falsche Hoehe faellt hier nicht auf — dann faengt "
                 "dieser Prueflauf den Befund nicht");
    }

    // Die Schwelle, an der entschieden wird, ob eine gemeldete
    // Bildhoehe ein Maszstab ist oder die Ruecksetzvorgabe der
    // Maschine.
    //
    // From AetherSDR RadioModel.cpp:86 + :10994-11018 [@d58e2b8a] —
    // dort steht die Regel und ihre Begruendung: eine kleine Zahl
    // gehoert NICHT in den Dekoder, sonst klemmen die FFT-Bins in
    // einen flachen Boden. Am 2026-10-21 habe ich genau das gebaut:
    // die 8400 meldete `y_pixels=20`, ich nahm die 20 als Teiler, und
    // das Bild hatte zwanzig Stufen auf neunzig Dezibel.
    // ── Messwerte, Klasse 0x8002 ──────────────────────────────────
    //
    // Alle Zahlen hier stammen aus der Messreihe vom 2026-10-21 an
    // Martins FLEX-8400 (docs/protocols/flex-vita49-gemessen.md §5b),
    // nicht aus einer Herleitung.
    void messwertePaareWerdenGelesen()
    {
        const QByteArray p = messwertPaket({{10, 128}, {1, -11469}});
        const auto werte = FlexVita::meterSamples(p);
        QCOMPARE(werte.size(), 2);
        // Index 10 heisst `SWR` und kam als roh 128.
        QCOMPARE(werte.at(0).index, quint16(10));
        QCOMPARE(werte.at(0).raw,   qint16(128));
        // Index 1 heisst `MICPEAK`; negative Rohwerte muessen als
        // VORZEICHENBEHAFTET gelesen werden, sonst wird aus -89,6 dBFS
        // ein Wert um +422.
        QCOMPARE(werte.at(1).index, quint16(1));
        QCOMPARE(werte.at(1).raw,   qint16(-11469));
    }

    // Der Rumpf war in allen 653 gemessenen Paketen durch 4 teilbar.
    // Ein Rest heisst, dass wir den Aufbau falsch verstanden haben —
    // dann lieber nichts melden als ein halbes Paar.
    void einAngebrochenesPaarWirdVerworfen()
    {
        QByteArray p = messwertPaket({{10, 128}});
        p.append(static_cast<char>(0x00));   // ein Byte zu viel
        QVERIFY(FlexVita::meterSamples(p).isEmpty());
    }

    // DER Fund aus §5b, den man nicht raten darf.
    void derTeilerHaengtAnDerEinheit()
    {
        // dB-artig und SWR: /128. `SWR` roh 128 ergab genau 1,000.
        QCOMPARE(*FlexVita::meterScaled(128, QStringLiteral("SWR")), 1.0);
        QCOMPARE(*FlexVita::meterScaled(0, QStringLiteral("dBm")), 0.0);
        QVERIFY(qFuzzyCompare(
            *FlexVita::meterScaled(-19200, QStringLiteral("dBFS")), -150.0));

        // Volts: /256 — belegt ueber den erklaerten Bereich 10,5…15,0.
        // `+13.8A` kam als roh 3495.
        const double a = *FlexVita::meterScaled(3495, QStringLiteral("Volts"));
        QVERIFY2(a > 10.5 && a < 15.0,
                 qPrintable(QStringLiteral("13,8-V-Schiene ausserhalb: %1")
                                .arg(a)));
        QVERIFY(qFuzzyCompare(a, 3495.0 / 256.0));

        // Die Gegenprobe, die den Fund ueberhaupt erst ergab: mit /128
        // laege dieselbe Schiene bei 27,3 V — weit ausserhalb.
        QVERIFY(3495.0 / 128.0 > 15.0);
    }

    // degC durch 64 (2026-11-18). Die Zahlen sind die vom Geraet: roh
    // 1405 stand nach einer halben Stunde ohne Sendung, roh 2479 unter
    // FT8. Die Gegenprobe ist dieselbe wie bei den Spannungen oben —
    // nur dass hier nicht der erklaerte Bereich trennt, sondern das
    // Zimmer: mit /128 und /256 waere die eingeschaltete Maschine
    // kaelter als jede bewohnte Stube.
    void temperaturWirdDurch64Geteilt()
    {
        const auto ruhe = FlexVita::meterScaled(1405, QStringLiteral("degC"));
        const auto warm = FlexVita::meterScaled(2479, QStringLiteral("degC"));
        QVERIFY(ruhe.has_value());
        QVERIFY(warm.has_value());
        QVERIFY(qFuzzyCompare(*ruhe, 1405.0 / 64.0));
        QVERIFY(qFuzzyCompare(*warm, 2479.0 / 64.0));
        QVERIFY2(*ruhe > 18.0 && *ruhe < 26.0,
                 qPrintable(QStringLiteral("Ruhewert %1").arg(*ruhe)));
        QVERIFY(1405.0 / 128.0 < 12.0);
        QVERIFY(1405.0 / 256.0 < 6.0);
    }

    // „Unbekannt ist ein Strich, keine Null" (HAUSSTIL Regel 7).
    // Fuer RPM und Amps liegen mehrere Teiler im erklaerten Bereich;
    // der Bereich entscheidet dort also nichts, und eine Zahl
    // auszugeben hiesse, eine Messung zu behaupten, die niemand
    // gemacht hat. degF kam an der Maschine nie vor.
    void unbelegteEinheitenGebenKeineZahl()
    {
        QVERIFY(!FlexVita::meterScaled(1505, QStringLiteral("degF")));
        QVERIFY(!FlexVita::meterScaled(1060, QStringLiteral("RPM")));
        QVERIFY(!FlexVita::meterScaled(300,  QStringLiteral("Amps")));
        QVERIFY(!FlexVita::meterScaled(1,    QStringLiteral("Unsinn")));
    }

    void vorgabehoeheIstKeinMaszstab()
    {
        // Was die 8400 nach dem Anlegen wirklich meldet.
        QVERIFY2(RadioModel::flexHoeheIstVorgabe(20),
                 "20 ist die Ruecksetzvorgabe der Maschine, kein Maszstab");
        QVERIFY(RadioModel::flexHoeheIstVorgabe(1));
        QVERIFY(RadioModel::flexHoeheIstVorgabe(50));

        // Die Grenze selbst gehoert noch zur Vorgabe.
        QVERIFY(RadioModel::flexHoeheIstVorgabe(100));
        QVERIFY(!RadioModel::flexHoeheIstVorgabe(101));

        // Und was ein Client bekommt, der wirklich ein Bild hat.
        QVERIFY2(!RadioModel::flexHoeheIstVorgabe(700),
                 "700 ist die Hoehe, um die AetherSDR bittet");
        QVERIFY(!RadioModel::flexHoeheIstVorgabe(1000));
    }

    void lueckenverfolgung()
    {
        FlexBinCoverage c;
        c.reset(10);
        QVERIFY(!c.isComplete());
        QVERIFY(c.markRange(0, 5));
        QCOMPARE(c.uniqueValues(), 5);
        QVERIFY(!c.isComplete());

        // Dieselben Positionen nochmal: nichts Neues.
        QVERIFY(!c.markRange(0, 5));
        QCOMPARE(c.uniqueValues(), 5);

        // Überlappend: nur das Neue zählt.
        QVERIFY(c.markRange(3, 5));
        QCOMPARE(c.uniqueValues(), 8);

        QVERIFY(c.markRange(8, 2));
        QVERIFY(c.isComplete());

        // Grenzen.
        c.reset(10);
        QVERIFY(!c.markRange(-1, 2));
        QVERIFY(!c.markRange(9, 2));
        QVERIFY(!c.markRange(0, 0));
        QCOMPARE(c.uniqueValues(), 0);
    }
};

QTEST_APPLESS_MAIN(TestFlexVitaReader)
#include "tst_flex_vita_reader.moc"
