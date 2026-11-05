// =================================================================
// third_party/mshv_msk144/msk144_crc13.cpp  (Longpath)
// =================================================================
//
// Herkunft, Messung und der Grund, warum ein falscher CRC-13 nicht
// auffaellt: siehe msk144_crc13.h.
//
// =================================================================
// Modification history (Longpath):
//   2026-11-04 — Original for Longpath by Martin Fischer (OE5SOS),
//                 AI-assisted via Anthropic Claude (Claude Code).
// =================================================================

// no-port-check: Longpath-original, siehe Kopf von msk144_crc13.h.

#include "msk144_crc13.h"

uint16_t msk144_crc13(const unsigned char* data, int length)
{
    if (data == nullptr || length <= 0) {
        return 0;
    }

    // Das Schieberegister braucht 14 Bit Platz: dreizehn fuer den
    // Rest und eines, das beim Hineinschieben oben herausfaellt und
    // daran erkannt wird.
    uint32_t rem = 0;
    for (int i = 0; i < length; ++i) {
        for (int b = 7; b >= 0; --b) {
            rem = (rem << 1) | uint32_t((data[i] >> b) & 1u);
            if ((rem & (1u << 13)) != 0u) {
                // Das Polynom ist abgeschnitten (x^13 ist nur
                // gedacht). Mit dem Bit 13 zusammen ge-xort faellt
                // es im selben Schritt weg.
                rem ^= uint32_t(kMsk144Poly13) | (1u << 13);
            }
        }
    }
    return uint16_t(rem & 0x1FFFu);
}
