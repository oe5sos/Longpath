// =================================================================
// tests/tst_msk144_crc13.cpp  (Longpath)
// =================================================================
//
// CRC-13, gegen boost gemessen.
//
// Die Erwartungswerte sind **nicht gerechnet**. Sie kommen aus einem
// Programm, das `boost::augmented_crc<13, 0x15D7>` aus MSHVs eigener
// boost-Kopie (`src/HvMsPlayer/libsound/boost/crc.hpp`) gegen diese
// Fassung gefahren hat, am 2026-11-04:
//
//     ungleich: 0 von 200000
//
// Warum das so sorgfaeltig sein muss: ein falscher CRC-13 erzeugt
// keine falschen Zeilen, er laesst **keine** durch. Jede richtig
// dekodierte Nachricht fliegt am Tor heraus, und das sieht aus wie
// „keine Station da". Bei Meteorscatter, wo minutenlang nichts
// kommt, faellt das wochenlang nicht auf.
//
// =================================================================
// Modification history (Longpath):
//   2026-11-04 — Original for Longpath by Martin Fischer (OE5SOS),
//                 AI-assisted via Anthropic Claude (Claude Code).
// =================================================================

#include <QtTest>

#include "msk144_crc13.h"

class TstMsk144Crc13 : public QObject
{
    Q_OBJECT

private slots:

    /// Die zwoelf gemessenen Werte. Jeder Block hat die letzten 13
    /// Bit auf null — so, wie `chkcrc13a` ruft.
    void dieGemessenenWerteStimmen()
    {
        struct Fall
        {
            unsigned char d[12];
            uint16_t soll;
        };
        // gemessen gegen boost::augmented_crc<13,0x15D7>, 2026-11-04
        static const Fall faelle[] = {
            { {0x00,0x1F,0x3E,0x5D,0x7C,0x9B,0xBA,0xD9,0xF8,0x10,0x00,0x00}, 0x1639 },
            { {0x11,0x30,0x4F,0x6E,0x8D,0xAC,0xCB,0xEA,0x09,0x28,0x00,0x00}, 0x15A7 },
            { {0x22,0x41,0x60,0x7F,0x9E,0xBD,0xDC,0xFB,0x1A,0x38,0x00,0x00}, 0x0E5D },
            { {0x33,0x52,0x71,0x90,0xAF,0xCE,0xED,0x0C,0x2B,0x48,0x00,0x00}, 0x1A57 },
            { {0x44,0x63,0x82,0xA1,0xC0,0xDF,0xFE,0x1D,0x3C,0x58,0x00,0x00}, 0x0AFC },
            { {0x55,0x74,0x93,0xB2,0xD1,0xF0,0x0F,0x2E,0x4D,0x68,0x00,0x00}, 0x0540 },
            { {0x66,0x85,0xA4,0xC3,0xE2,0x01,0x20,0x3F,0x5E,0x78,0x00,0x00}, 0x00BF },
            { {0x77,0x96,0xB5,0xD4,0xF3,0x12,0x31,0x50,0x6F,0x88,0x00,0x00}, 0x0CCC },
            { {0x88,0xA7,0xC6,0xE5,0x04,0x23,0x42,0x61,0x80,0x98,0x00,0x00}, 0x0EBB },
            { {0x99,0xB8,0xD7,0xF6,0x15,0x34,0x53,0x72,0x91,0xB0,0x00,0x00}, 0x0006 },
        };
        for (const Fall& f : faelle) {
            const uint16_t ist = msk144_crc13(f.d, 12);
            QVERIFY2(ist == f.soll,
                     qPrintable(QStringLiteral("ist 0x%1, soll 0x%2")
                                    .arg(ist, 4, 16, QLatin1Char('0'))
                                    .arg(f.soll, 4, 16, QLatin1Char('0'))));
        }
    }

    /// Alles null gibt null. Klingt selbstverstaendlich, ist aber der
    /// Fall, der einen falschen Anfangswert sofort zeigt: mit
    /// Init = 0x1FFF kaeme hier NICHT null heraus.
    void allesNullGibtNull()
    {
        unsigned char d[12] = {0};
        QCOMPARE(msk144_crc13(d, 12), uint16_t(0x0000));
    }

    /// Ein einzelnes Bit, ganz vorne. Gemessen: 0x12D6. Das ist der
    /// Fall, der ein vertauschtes Bitende (LSB zuerst statt MSB)
    /// auffliegen laesst.
    void einEinzelnesBitGanzVorne()
    {
        unsigned char d[12] = {0};
        d[0] = 0x80;
        QCOMPARE(msk144_crc13(d, 12), uint16_t(0x12D6));
    }

    /// Das Polynom ist das, was WSJT-X und MSHV nennen. Steht hier,
    /// damit ein stiller Austausch auffliegt.
    void dasPolynomIstDasVonWsjtx()
    {
        QCOMPARE(kMsk144Poly13, uint16_t(0x15D7));
    }

    /// Ein geaendertes Bit aendert den CRC — sonst waere das Tor
    /// nutzlos. Ueber alle 96 Bitlagen geprueft.
    void jedesEinzelneBitAendertDenCrc()
    {
        unsigned char grund[12] =
            {0x5A,0x3C,0xF0,0x0F,0x99,0x66,0xA5,0x11,0x22,0x30,0x00,0x00};
        const uint16_t ohne = msk144_crc13(grund, 12);
        int gleich = 0;
        for (int bit = 0; bit < 96; ++bit) {
            unsigned char d[12];
            memcpy(d, grund, 12);
            d[bit / 8] ^= (unsigned char)(1u << (7 - (bit % 8)));
            if (msk144_crc13(d, 12) == ohne) { ++gleich; }
        }
        QVERIFY2(gleich == 0,
                 qPrintable(QStringLiteral("%1 Bitlagen aendern den CRC nicht")
                                .arg(gleich)));
    }

    /// Der Rest bleibt in 13 Bit. Ein Ueberlauf waere hier sichtbar.
    void derRestPasstInDreizehnBit()
    {
        unsigned z = 7;
        for (int lauf = 0; lauf < 5000; ++lauf) {
            unsigned char d[12];
            for (int i = 0; i < 12; ++i) {
                z = z * 1664525u + 1013904223u;
                d[i] = (unsigned char)((z >> 16) & 0xFFu);
            }
            QVERIFY(msk144_crc13(d, 12) <= 0x1FFFu);
        }
    }

    /// Die Laenge wird beachtet: derselbe Anfang, verschiedene
    /// Laengen, verschiedene Ergebnisse.
    void dieLaengeWirdBeachtet()
    {
        unsigned char d[12] =
            {0x5A,0x3C,0xF0,0x0F,0x99,0x66,0xA5,0x11,0x22,0x30,0x00,0x00};
        QVERIFY(msk144_crc13(d, 12) != msk144_crc13(d, 10));
        QVERIFY(msk144_crc13(d, 10) != msk144_crc13(d, 8));
    }

    void nullzeigerUndNulllaengeGebenNull()
    {
        QCOMPARE(msk144_crc13(nullptr, 12), uint16_t(0));
        unsigned char d[4] = {1,2,3,4};
        QCOMPARE(msk144_crc13(d, 0), uint16_t(0));
        QCOMPARE(msk144_crc13(d, -3), uint16_t(0));
    }
};

QTEST_APPLESS_MAIN(TstMsk144Crc13)
#include "tst_msk144_crc13.moc"
