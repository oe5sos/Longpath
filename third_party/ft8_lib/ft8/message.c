#include "message.h"
#include "text.h"
#include <stdlib.h>
#include <string.h>

#define LOG_LEVEL LOG_WARN
#include "debug.h"

// ── Longpath-Abweichung (2026-10-22): stpcpy fuer MSVC ──────────────────
//
// ftx_message_decode_std() unten benutzt stpcpy(). Das ist POSIX und in
// den C-Bibliotheken von GCC und Clang enthalten, in der von Microsoft
// nicht -- der Binder meldet dort:
//
//     ft8_static.lib(message.c.obj) : error LNK2019: unresolved external
//         symbol stpcpy referenced in function ftx_message_decode_std
//     Longpath.exe : fatal error LNK1120: 1 unresolved externals
//
// Derselbe Grund wie bei den Arrays variabler Laenge in decode.c,
// monitor.c und gfsk.c (siehe FT8LIB-PROVENANCE.md): die CI baut Windows
// mit MinGW und sieht es nicht, das Release baut mit MSVC.
//
// Der Ersatz haelt denselben Vertrag: src nach dst kopieren, einschliesslich
// der abschliessenden Null, und den Zeiger AUF diese Null zurueckgeben.
// Nur fuer MSVC uebersetzt -- ueberall sonst bleibt die Bibliothek
// unberuehrt und benutzt ihr eigenes stpcpy.
#ifdef _MSC_VER
static char* stpcpy(char* dst, const char* src)
{
    size_t len = strlen(src);
    memcpy(dst, src, len + 1);
    return dst + len;
}
#endif

#define MAX22    ((uint32_t)4194304ul)
#define NTOKENS  ((uint32_t)2063592ul)
#define MAXGRID4 ((uint16_t)32400ul)

////////////////////////////////////////////////////// Static function prototypes //////////////////////////////////////////////////////////////

static void add_brackets(char* result, const char* original, int length);

/// Compute hash value for a callsign and save it in a hash table via the provided callsign hash interface.
/// @param[in] hash_if  Callsign hash interface
/// @param[in] callsign Callsign (up to 11 characters, trimmed)
/// @param[out] n22_out Pointer to store 22-bit hash value (can be NULL)
/// @param[out] n12_out Pointer to store 12-bit hash value (can be NULL)
/// @param[out] n10_out Pointer to store 10-bit hash value (can be NULL)
/// @return True on success
static bool save_callsign(const ftx_callsign_hash_interface_t* hash_if, const char* callsign, uint32_t* n22_out, uint16_t* n12_out, uint16_t* n10_out);
// Longpath 2026-11-04: steht weiter unten, wird aber von
// ftx_message_encode() schon vorher gebraucht.
static ftx_message_rc_t encode_eu_vhf_text(ftx_message_t* msg,
    ftx_callsign_hash_interface_t* hash_if, const char* message_text);
static bool lookup_callsign(const ftx_callsign_hash_interface_t* hash_if, ftx_callsign_hash_type_t hash_type, uint32_t hash, char* callsign);

/// returns the numeric value if it matches "CQ nnn" or "CQ a[bcd]", otherwise -1
static int parse_cq_modifier(const char* string);

/// Pack a special token, a 22-bit hash code, or a valid base call into a 29-bit integer.
static int32_t pack28(const char* callsign, const ftx_callsign_hash_interface_t* hash_if, uint8_t* ip);

/// Unpack a callsign from 28+1 bit field in the payload of the standard message (type 1 or type 2).
/// @param[in] n29     29-bit integer, e.g. n29a or n29b, containing encoded callsign, plus suffix flag (1 bit) as LSB
/// @param[in] i3      Payload type (3 bits), 1 or 2
/// @param[in] hash_if Callsign hash table interface (can be NULL)
/// @param[out] result Unpacked callsign (max size: 13 characters including the terminating \0)
static int unpack28(uint32_t n28, uint8_t ip, uint8_t i3, const ftx_callsign_hash_interface_t* hash_if, char* result, ftx_field_t* field_type);

/// Pack a non-standard base call into a 28-bit integer.
static bool pack58(const ftx_callsign_hash_interface_t* hash_if, const char* callsign, uint64_t* n58);

/// Unpack a non-standard base call from a 58-bit integer.
static bool unpack58(uint64_t n58, const ftx_callsign_hash_interface_t* hash_if, char* callsign);

static uint16_t packgrid(const char* grid4);
static int unpackgrid(uint16_t igrid4, uint8_t ir, char* extra, ftx_field_t* extra_field_type);

/////////////////////////////////////////////////////////// Exported functions /////////////////////////////////////////////////////////////////

void ftx_message_init(ftx_message_t* msg)
{
    memset((void*)msg, 0, sizeof(ftx_message_t));
}

uint8_t ftx_message_get_i3(const ftx_message_t* msg)
{
    // Extract i3 (bits 74..76)
    uint8_t i3 = (msg->payload[9] >> 3) & 0x07u;
    return i3;
}

uint8_t ftx_message_get_n3(const ftx_message_t* msg)
{
    // Extract n3 (bits 71..73)
    uint8_t n3 = ((msg->payload[8] << 2) & 0x04u) | ((msg->payload[9] >> 6) & 0x03u);
    return n3;
}

ftx_message_type_t ftx_message_get_type(const ftx_message_t* msg)
{
    // Extract i3 (bits 74..76)
    uint8_t i3 = (msg->payload[9] >> 3) & 0x07u;

    switch (i3)
    {
    case 0: {
        // Extract n3 (bits 71..73)
        uint8_t n3 = ((msg->payload[8] << 2) & 0x04u) | ((msg->payload[9] >> 6) & 0x03u);

        switch (n3)
        {
        case 0:
            return FTX_MESSAGE_TYPE_FREE_TEXT;
        case 1:
            return FTX_MESSAGE_TYPE_DXPEDITION;
        case 2:
            return FTX_MESSAGE_TYPE_EU_VHF;
        case 3:
        case 4:
            return FTX_MESSAGE_TYPE_ARRL_FD;
        case 5:
            return FTX_MESSAGE_TYPE_TELEMETRY;
        default:
            return FTX_MESSAGE_TYPE_UNKNOWN;
        }
        break;
    }
    case 1:
    case 2:
        return FTX_MESSAGE_TYPE_STANDARD;
        break;
    case 3:
        return FTX_MESSAGE_TYPE_ARRL_RTTY;
        break;
    case 4:
        return FTX_MESSAGE_TYPE_NONSTD_CALL;
        break;
    case 5:
        return FTX_MESSAGE_TYPE_WWROF;
    default:
        return FTX_MESSAGE_TYPE_UNKNOWN;
    }
}

ftx_message_rc_t ftx_message_encode(ftx_message_t* msg, ftx_callsign_hash_interface_t* hash_if, const char* message_text)
{
    char call_to[12];
    char call_de[12];
    char extra[20];

    const char* parse_position = message_text;
    const bool is_cq = starts_with(message_text, "CQ ");
    if (is_cq) {
        parse_position += 3;
        memset(call_to, 0, sizeof(call_to));

        // copy the next token temporarily (for the debug message)
        copy_token(call_de, 12, parse_position);
        LOG(LOG_DEBUG, "next token after CQ: '%s' in '%s'\n", call_de, message_text);

        // see if the word after CQ matches the a[bcd] or nnn pattern, and append to call_to
        int cq_modifier_v = parse_cq_modifier(message_text);
        if (cq_modifier_v >= 0) {
            // treat "CQ nnn" or "CQ a[bcd]" as a single token:
            // copy the CQ and then the next token to call_to
            memcpy(call_to, "CQ \0", 4);
            parse_position = copy_token(call_to + 3, sizeof(call_to) - 3, parse_position);
            LOG(LOG_DEBUG, "CQ modifier encoding %d; parse_pos after CQ: %s in %s\n", cq_modifier_v, parse_position, message_text);
        } else {
            memcpy(call_to, "CQ\0", 3);
            // the next token should be call_de, which we will get below
        }
    } else {
        // else it's not a CQ: expect first token to be the "to" callsign
        parse_position = copy_token(call_to, sizeof(call_to), parse_position);
    }
    // now we are fairly sure the next word should be the "de" callsign
    parse_position = copy_token(call_de, sizeof(call_de), parse_position);
    // and the word after that may be a grid or signal report
    parse_position = copy_token(extra, sizeof(extra), parse_position);

    LOG(LOG_DEBUG, "ftx_message_encode: parsed '%s' '%s' '%s'; remaining chars '%s'\n", call_to, call_de, extra, parse_position);

    if (call_to[sizeof(call_to) - 1] != '\0')
    {
        // token too long
        return FTX_MESSAGE_RC_ERROR_CALLSIGN1;
    }
    if (call_de[sizeof(call_de) - 1] != '\0')
    {
        // token too long
        return FTX_MESSAGE_RC_ERROR_CALLSIGN2;
    }
    if (extra[sizeof(extra) - 1] != '\0')
    {
        // token too long
        return FTX_MESSAGE_RC_ERROR_GRID;
    }

    ftx_message_rc_t rc;
    if (!parse_position[0]) {
        // up to 3 tokens with no leftovers
        rc = ftx_message_encode_std(msg, hash_if, call_to, call_de, extra);
        if (rc == FTX_MESSAGE_RC_OK)
            return rc;
        LOG(LOG_DEBUG, "   ftx_message_encode_std failed: %d\n", rc);
        rc = ftx_message_encode_nonstd(msg, hash_if, call_to, call_de, extra);
        if (rc == FTX_MESSAGE_RC_OK)
            return rc;
        LOG(LOG_DEBUG, "   ftx_message_encode_nonstd failed: %d\n", rc);
    }
    // Longpath 2026-11-04: der EU-VHF-Contest VOR dem Freitext.
    //
    // Die Reihenfolge ist die von WSJT-X: `pack77` prueft Typ 5 als
    // letzten Sonderfall und faellt erst DANN auf Freitext zurueck
    // (`packjt77.f90:186-190`). Andersherum landete jeder
    // Contest-Austausch als Freitext auf dem Band -- lesbar nur fuer
    // den, der dasselbe falsch macht.
    rc = encode_eu_vhf_text(msg, hash_if, message_text);
    if (rc == FTX_MESSAGE_RC_OK)
        return rc;
    LOG(LOG_DEBUG, "   encode_eu_vhf_text failed: %d\n", rc);

    rc = ftx_message_encode_free(msg, message_text);
    if (rc == FTX_MESSAGE_RC_OK)
        return rc;
    LOG(LOG_DEBUG, "   ftx_message_encode_free failed: %d\n", rc);

    return rc;
}

ftx_message_rc_t ftx_message_encode_std(ftx_message_t* msg, ftx_callsign_hash_interface_t* hash_if, const char* call_to, const char* call_de, const char* extra)
{
    uint8_t ipa, ipb;

    LOG(LOG_DEBUG, "ftx_message_encode_std '%s' '%s' '%s'\n", call_to, call_de, extra);

    int32_t n28a = pack28(call_to, hash_if, &ipa);
    int32_t n28b = pack28(call_de, hash_if, &ipb);
    LOG(LOG_DEBUG, "   n29a = %d, n29b = %d\n", n28a, n28b);

    if (n28a < 0)
        return FTX_MESSAGE_RC_ERROR_CALLSIGN1;
    if (n28b < 0)
        return FTX_MESSAGE_RC_ERROR_CALLSIGN2;

    uint8_t i3 = 1; // No suffix or /R
    if (ends_with(call_to, "/P") || ends_with(call_de, "/P"))
    {
        i3 = 2; // Suffix /P for EU VHF contest
        if (ends_with(call_to, "/R") || ends_with(call_de, "/R"))
        {
            return FTX_MESSAGE_RC_ERROR_SUFFIX;
        }
    }

    char* slash_de = strchr(call_de, '/');
    uint8_t icq = (uint8_t)equals(call_to, "CQ") || starts_with(call_to, "CQ ");
    if (slash_de && (slash_de - call_de >= 2) && icq && !(equals(slash_de, "/P") || equals(slash_de, "/R")))
    {
        return FTX_MESSAGE_RC_ERROR_CALLSIGN2; // nonstandard call: need a type 4 message
    }

    uint16_t igrid4 = packgrid(extra);
    LOG(LOG_DEBUG, "igrid4 = %d\n", igrid4);

    // Shift in ipa and ipb bits into n28a and n28b
    uint32_t n29a = ((uint32_t)n28a << 1) | ipa;
    uint32_t n29b = ((uint32_t)n28b << 1) | ipb;

    // TODO: check for suffixes
    if (ends_with(call_to, "/R"))
        n29a |= 1; // ipa = 1
    else if (ends_with(call_to, "/P"))
    {
        n29a |= 1; // ipa = 1
        i3 = 2;
    }

    // Pack into (28 + 1) + (28 + 1) + (1 + 15) + 3 bits
    msg->payload[0] = (uint8_t)(n29a >> 21);
    msg->payload[1] = (uint8_t)(n29a >> 13);
    msg->payload[2] = (uint8_t)(n29a >> 5);
    msg->payload[3] = (uint8_t)(n29a << 3) | (uint8_t)(n29b >> 26);
    msg->payload[4] = (uint8_t)(n29b >> 18);
    msg->payload[5] = (uint8_t)(n29b >> 10);
    msg->payload[6] = (uint8_t)(n29b >> 2);
    msg->payload[7] = (uint8_t)(n29b << 6) | (uint8_t)(igrid4 >> 10);
    msg->payload[8] = (uint8_t)(igrid4 >> 2);
    msg->payload[9] = (uint8_t)(igrid4 << 6) | (uint8_t)(i3 << 3);

    return FTX_MESSAGE_RC_OK;
}

ftx_message_rc_t ftx_message_encode_nonstd(ftx_message_t* msg, ftx_callsign_hash_interface_t* hash_if, const char* call_to, const char* call_de, const char* extra)
{
    uint8_t i3 = 4;

    LOG(LOG_DEBUG, "ftx_message_encode_nonstd '%s' '%s' '%s'\n", call_to, call_de, extra);

    uint8_t icq = (uint8_t)equals(call_to, "CQ") || starts_with(call_to, "CQ ");
    int len_call_to = strlen(call_to);
    int len_call_de = strlen(call_de);

    if ((icq == 0) && ((len_call_to < 3)))
        return FTX_MESSAGE_RC_ERROR_CALLSIGN1;
    if ((len_call_de < 3))
        return FTX_MESSAGE_RC_ERROR_CALLSIGN2;

    uint8_t iflip;
    uint16_t n12;
    uint64_t n58;
    uint8_t nrpt;

    const char* call58;

    if (icq == 0)
    {
        // choose which of the callsigns to encode as plain-text (58 bits) or hash (12 bits)
        iflip = 0; // call_de will be sent plain-text
        if (call_de[0] == '<' && call_de[len_call_to - 1] == '>')
        {
            iflip = 1;
        }

        const char* call12;
        call12 = (iflip == 0) ? call_to : call_de;
        call58 = (iflip == 0) ? call_de : call_to;
        if (!save_callsign(hash_if, call12, NULL, &n12, NULL))
        {
            return FTX_MESSAGE_RC_ERROR_CALLSIGN1;
        }
    }
    else
    {
        iflip = 0;
        n12 = 0;
        call58 = call_de;
        LOG(LOG_DEBUG, "CQ: 58-bit '%s'; omitting grid '%s'\n", call58, extra);
    }

    if (!pack58(hash_if, call58, &n58))
    {
        return FTX_MESSAGE_RC_ERROR_CALLSIGN2;
    }

    if (icq != 0)
        nrpt = 0;
    else if (equals(extra, "RRR"))
        nrpt = 1;
    else if (equals(extra, "RR73"))
        nrpt = 2;
    else if (equals(extra, "73"))
        nrpt = 3;
    else
        nrpt = 0;

    // Pack into 12 + 58 + 1 + 2 + 1 + 3 == 77 bits
    // write(c77,1010) n12,n58,iflip,nrpt,icq,i3
    // format(b12.12,b58.58,b1,b2.2,b1,b3.3)
    msg->payload[0] = (uint8_t)(n12 >> 4);
    msg->payload[1] = (uint8_t)(n12 << 4) | (uint8_t)(n58 >> 54);
    msg->payload[2] = (uint8_t)(n58 >> 46);
    msg->payload[3] = (uint8_t)(n58 >> 38);
    msg->payload[4] = (uint8_t)(n58 >> 30);
    msg->payload[5] = (uint8_t)(n58 >> 22);
    msg->payload[6] = (uint8_t)(n58 >> 14);
    msg->payload[7] = (uint8_t)(n58 >> 6);
    msg->payload[8] = (uint8_t)(n58 << 2) | (uint8_t)(iflip << 1) | (uint8_t)(nrpt >> 1);
    msg->payload[9] = (uint8_t)(nrpt << 7) | (uint8_t)(icq << 6) | (uint8_t)(i3 << 3);

    return FTX_MESSAGE_RC_OK;
}

ftx_message_rc_t ftx_message_encode_free(ftx_message_t* msg, const char* text)
{
    uint8_t str_len = strlen(text);
    if (str_len > 13)
    {
        // Too long text
        return FTX_MESSAGE_RC_ERROR_TYPE;
    }

    uint8_t b71[9];
    memset(b71, 0, 9);
    int8_t cid;
    char c;

    for (int idx = 0; idx < 13; idx++)
    {
        if (idx < str_len)
        {
            c = text[idx];
        }
        else
        {
            c = ' ';
        }
        cid = nchar(c, FT8_CHAR_TABLE_FULL);
        if (cid == -1)
        {
            return FTX_MESSAGE_RC_ERROR_TYPE;
        }
        uint16_t rem = cid;
        for (int i = 8; i >= 0; i--)
        {
            rem += b71[i] * 42;
            b71[i] = rem & 0xff;
            rem = rem >> 8;
        }
    }
    ftx_message_rc_t ret = ftx_message_encode_telemetry(msg, b71);
    msg->payload[9] = 0; // i3.n3 = 0.0; etc.
    return ret;
}

// TODO set byte 9? or must the caller do it?
ftx_message_rc_t ftx_message_encode_telemetry(ftx_message_t* msg, const uint8_t* telemetry)
{
    // Shift bits in telemetry left by 1 bit to right-align the data
    uint8_t carry = 0;
    for (int i = 8; i >= 0; --i)
    {
        msg->payload[i] = (telemetry[i] << 1) | (carry >> 7);
        carry = telemetry[i] & 0x80;
    }
    return FTX_MESSAGE_RC_OK;
}

ftx_message_rc_t ftx_message_decode(const ftx_message_t* msg, ftx_callsign_hash_interface_t* hash_if, char* message, ftx_message_offsets_t* offsets)
{
    ftx_message_rc_t rc;

    char buf[35]; // 13 + 13 + 6 (std/nonstd) / 14 (free text) / 19 (telemetry)
    char* field1 = buf;
    char* field2 = buf + 14;
    char* field3 = buf + 14 + 14;

    message[0] = '\0';
    for (int i = 0; i < FTX_MAX_MESSAGE_FIELDS; ++i)
    {
        offsets->types[i] = FTX_FIELD_UNKNOWN;
        offsets->offsets[i] = -1;
    }

    ftx_message_type_t msg_type = ftx_message_get_type(msg);
    switch (msg_type)
    {
    case FTX_MESSAGE_TYPE_STANDARD:
        rc = ftx_message_decode_std(msg, hash_if, field1, field2, field3, offsets->types);
        break;
    case FTX_MESSAGE_TYPE_NONSTD_CALL:
        rc = ftx_message_decode_nonstd(msg, hash_if, field1, field2, field3, offsets->types);
        break;
    case FTX_MESSAGE_TYPE_FREE_TEXT:
        ftx_message_decode_free(msg, field1);
        field2 = NULL;
        field3 = NULL;
        rc = FTX_MESSAGE_RC_OK;
        break;
    case FTX_MESSAGE_TYPE_TELEMETRY:
        ftx_message_decode_telemetry_hex(msg, field1);
        field2 = NULL;
        field3 = NULL;
        rc = FTX_MESSAGE_RC_OK;
        break;
    case FTX_MESSAGE_TYPE_DXPEDITION:
        // Schreibt den fertigen Satz direkt: er passt nicht in die
        // drei 14-Byte-Felder (siehe ftx_message_decode_dxpedition).
        rc = ftx_message_decode_dxpedition(msg, hash_if, message,
                                           offsets->types);
        field1 = NULL;
        field2 = NULL;
        field3 = NULL;
        break;
    case FTX_MESSAGE_TYPE_WWROF:
        // Der Name taeuscht: das ist der EU-VHF-Contest (siehe die
        // Anmerkung an der Aufzaehlung in message.h). Schreibt den
        // fertigen Satz direkt, weil der Austausch kein eigenes Feld
        // der drei 14-Byte-Felder ist.
        rc = ftx_message_decode_eu_vhf(msg, hash_if, message,
                                       offsets->types);
        field1 = NULL;
        field2 = NULL;
        field3 = NULL;
        break;
    default:
        // not handled yet
        field1 = NULL;
        rc = FTX_MESSAGE_RC_ERROR_TYPE;
        break;
    }

    if (field1 != NULL)
    {
        // TODO join fields via whitespace
        const char* message_start = message;
        message = append_string(message, field1);
        offsets->offsets[0] = 0;
        if (field2 != NULL)
        {
            message = append_string(message, " ");
            offsets->offsets[1] = message - message_start;
            message = append_string(message, field2);
            if ((field3 != NULL) && (field3[0] != 0))
            {
                message = append_string(message, " ");
                offsets->offsets[2] = message - message_start;
                message = append_string(message, field3);
            }
        }
    }

    return rc;
}

ftx_message_rc_t ftx_message_decode_std(const ftx_message_t* msg, ftx_callsign_hash_interface_t* hash_if,
    char* call_to, char* call_de, char* extra, ftx_field_t field_types[FTX_MAX_MESSAGE_FIELDS])
{
    uint32_t n29a, n29b;
    uint16_t igrid4;
    uint8_t ir;

    // Extract packed fields
    n29a = (msg->payload[0] << 21);
    n29a |= (msg->payload[1] << 13);
    n29a |= (msg->payload[2] << 5);
    n29a |= (msg->payload[3] >> 3);
    n29b = ((msg->payload[3] & 0x07u) << 26);
    n29b |= (msg->payload[4] << 18);
    n29b |= (msg->payload[5] << 10);
    n29b |= (msg->payload[6] << 2);
    n29b |= (msg->payload[7] >> 6);
    ir = ((msg->payload[7] & 0x20u) >> 5);
    igrid4 = ((msg->payload[7] & 0x1Fu) << 10);
    igrid4 |= (msg->payload[8] << 2);
    igrid4 |= (msg->payload[9] >> 6);

    // Extract i3 (bits 74..76)
    uint8_t i3 = (msg->payload[9] >> 3) & 0x07u;
    LOG(LOG_DEBUG, "decode_std() n28a=%d ipa=%d n28b=%d ipb=%d ir=%d igrid4=%d i3=%d\n", n29a >> 1, n29a & 1u, n29b >> 1, n29b & 1u, ir, igrid4, i3);

    call_to[0] = call_de[0] = extra[0] = '\0';

    // Unpack both callsigns
    if (unpack28(n29a >> 1, n29a & 1u, i3, hash_if, call_to, &field_types[0]) < 0)
    {
        return FTX_MESSAGE_RC_ERROR_CALLSIGN1;
    }
    if (unpack28(n29b >> 1, n29b & 1u, i3, hash_if, call_de, &field_types[1]) < 0)
    {
        return FTX_MESSAGE_RC_ERROR_CALLSIGN2;
    }
    if (unpackgrid(igrid4, ir, extra, &field_types[2]) < 0)
    {
        return FTX_MESSAGE_RC_ERROR_GRID;
    }

    LOG(LOG_INFO, "Decoded standard (type %d) message [%s] [%s] [%s]\n", i3, call_to, call_de, extra);
    return FTX_MESSAGE_RC_OK;
}

// ----------------------------------------------------------------------------
// 0.1  DXpedition Mode (Fox/Hound) -- Longpath-Erweiterung 2026-10-30
// ----------------------------------------------------------------------------
//
// Upstream laesst diesen Typ im switch von ftx_message_decode() in den
// default-Zweig laufen (FTX_MESSAGE_RC_ERROR_TYPE): jede Nachricht einer
// DX-Expedition im Fox-Betrieb faellt dort still durch, und der Hound
// sieht nie, dass er aufgerufen wurde.
//
// Der Aufbau kommt aus WSJT-X, nicht aus einer Vermutung:
//
// From WSJT-X lib/77bit/packjt77.f90:309-329 [v2.7.0] --
//     else if(i3.eq.0 .and. n3.eq.1) then
//   ! 0.1  K1ABC RR73; W9XYZ <KH1/KH7Z> -11   28 28 10 5       71
//        read(c77,1010) n28a,n28b,n10,n5
//   1010 format(2b28,b10,b5)
//        irpt=2*n5 - 30
//        ...
//        msg=trim(call_1)//' RR73; '//trim(call_2)//' '//trim(call_3)//' '//crpt
//
// Die beiden Punkte, an denen man sich vertut:
//   * Der Rapport laeuft in ZWEI-dB-Schritten (irpt = 2*n5 - 30), nicht
//     in einem. n5 = 0..31 ergibt -30..+32 dB.
//   * Das dritte Rufzeichen ist nur ein 10-Bit-Hash. Ohne Eintrag in der
//     Hash-Tabelle steht dort "<...>" -- das ist kein Fehler, sondern
//     alles, was im Paket steht. WSJT-X setzt an dieser Stelle das
//     eigene bzw. das eingestellte DX-Rufzeichen ein, wenn der Hash
//     passt; dieselbe Tabelle nutzt ft8_lib ueber hash_if.
//
// Der zusammengesetzte Satz passt nicht in die drei 14-Byte-Felder, die
// ftx_message_decode() sonst benutzt (ein 13-stelliges Rufzeichen plus
// " RR73;" sind 19 Zeichen). Darum schreibt dieser Dekoder den fertigen
// Text direkt, und der Aufrufer setzt field1 = NULL.
// Der sechsstellige Locator ALS 25 Bit -- die Gegenrichtung zu
// `to_grid6()` weiter unten.
//
// From WSJT-X `lib/77bit/packjt77.f90:1421-1428` [v2.7.0] --
//   `j1=(ichar(grid6(1:1))-ichar('A'))*18*10*10*24*24` ...
//   `igrid6=j1+j2+j3+j4+j5+j6`
//
// Gibt false, wenn eine Stelle ausserhalb ihres Bereichs liegt --
// dieselbe Pruefung, die WSJT-X als `is_grid6` vorschaltet.
static bool from_grid6(const char* g, uint32_t* out)
{
    if (g[0] < 'A' || g[0] > 'R') { return false; }
    if (g[1] < 'A' || g[1] > 'R') { return false; }
    if (g[2] < '0' || g[2] > '9') { return false; }
    if (g[3] < '0' || g[3] > '9') { return false; }
    if (g[4] < 'A' || g[4] > 'X') { return false; }
    if (g[5] < 'A' || g[5] > 'X') { return false; }
    *out = (uint32_t)(g[0] - 'A') * (18u * 10u * 10u * 24u * 24u)
         + (uint32_t)(g[1] - 'A') * (10u * 10u * 24u * 24u)
         + (uint32_t)(g[2] - '0') * (10u * 24u * 24u)
         + (uint32_t)(g[3] - '0') * (24u * 24u)
         + (uint32_t)(g[4] - 'A') * 24u
         + (uint32_t)(g[5] - 'A');
    return true;
}

// Ein Feld gross-endig ab Bit 0 in die Nutzlast legen.
static void put_bits(ftx_message_t* msg, int from_bit, int width, uint32_t value)
{
    for (int i = 0; i < width; ++i)
    {
        const int bit  = from_bit + i;
        const uint32_t v = (value >> (width - 1 - i)) & 1u;
        const int byte = bit / 8;
        const int rest = 7 - (bit % 8);
        if (v) { msg->payload[byte] |=  (uint8_t)(1u << rest); }
        else   { msg->payload[byte] &= (uint8_t)~(1u << rest); }
    }
}

// Den Contest-Austausch aus dem FERTIGEN Satz packen.
//
// Die Form, die WSJT-X erwartet und die `ftx_message_decode_eu_vhf()`
// auch wieder herausschreibt:
//
//     <OE1ABC> <OE5SOS> R 590003 IO91NP
//     <OE1ABC> <OE5SOS> 590003 IO91NP
//
// From WSJT-X `lib/77bit/packjt77.f90:1398-1404` [v2.7.0] --
//   `if(nwords.lt.4 .or. nwords.gt.5) return        !nwords must be 4 or 5`
//   `if(w(1)(1:1).ne.'<' .or. w(2)(1:1).ne.'<') return !Both calls must be hashed`
//   `if(nx.lt.520001 .or. nx.gt.594095) return   !Exchange between 520001 - 594095`
//   `if(.not.is_grid6(w(nwords)(1:6))) return    !Last word must be a valid grid6`
//
// Die spitzen Klammern sind Pflicht, nicht Schmuck: sie sagen, dass
// beide Rufzeichen gehasht uebertragen werden. Ein Satz ohne sie ist
// keine Typ-5-Nachricht, und ihn trotzdem so zu packen hiesse, zwei
// Rufzeichen wegzuwerfen, die der Absender im Klartext meinte.
static ftx_message_rc_t encode_eu_vhf_text(ftx_message_t* msg,
    ftx_callsign_hash_interface_t* hash_if, const char* message_text)
{
    char w[5][16];
    int nwords = 0;
    const char* p = message_text;
    while (*p != '\0' && nwords < 5)
    {
        while (*p == ' ') { ++p; }
        if (*p == '\0') { break; }
        int k = 0;
        while (*p != '\0' && *p != ' ' && k < 15) { w[nwords][k++] = *p++; }
        if (*p != '\0' && *p != ' ') { return FTX_MESSAGE_RC_ERROR_TYPE; }
        w[nwords][k] = '\0';
        ++nwords;
    }
    while (*p == ' ') { ++p; }
    if (*p != '\0') { return FTX_MESSAGE_RC_ERROR_TYPE; }  // mehr als 5
    if (nwords < 4) { return FTX_MESSAGE_RC_ERROR_TYPE; }

    // Beide Rufzeichen gehasht, sonst ist es ein anderer Typ.
    if (w[0][0] != '<' || w[1][0] != '<') { return FTX_MESSAGE_RC_ERROR_TYPE; }

    // Das „R" steht, wenn es da ist, als drittes Wort allein.
    bool is_r = false;
    if (nwords == 5)
    {
        if (w[2][0] != 'R' || w[2][1] != '\0') { return FTX_MESSAGE_RC_ERROR_TYPE; }
        is_r = true;
    }

    // Der Austausch ist EINE sechsstellige Zahl.
    const char* exch = w[nwords - 2];
    long nx = 0;
    for (int i = 0; exch[i] != '\0'; ++i)
    {
        if (exch[i] < '0' || exch[i] > '9') { return FTX_MESSAGE_RC_ERROR_TYPE; }
        nx = nx * 10 + (exch[i] - '0');
        if (nx > 999999L) { return FTX_MESSAGE_RC_ERROR_TYPE; }
    }
    if (nx < 520001L || nx > 594095L) { return FTX_MESSAGE_RC_ERROR_TYPE; }

    // Die Klammern abstreifen -- gehasht wird das Rufzeichen selbst.
    char call_to[14], call_de[14];
    int n = 0;
    for (int i = 1; w[0][i] != '\0' && w[0][i] != '>' && n < 13; ++i) { call_to[n++] = w[0][i]; }
    call_to[n] = '\0';
    n = 0;
    for (int i = 1; w[1][i] != '\0' && w[1][i] != '>' && n < 13; ++i) { call_de[n++] = w[1][i]; }
    call_de[n] = '\0';
    if (call_to[0] == '\0' || call_de[0] == '\0') { return FTX_MESSAGE_RC_ERROR_TYPE; }

    return ftx_message_encode_eu_vhf(msg, hash_if, call_to, call_de, is_r,
                                     (int)(nx / 10000L), (int)(nx % 10000L),
                                     w[nwords - 1]);
}

ftx_message_rc_t ftx_message_encode_eu_vhf(ftx_message_t* msg,
    ftx_callsign_hash_interface_t* hash_if, const char* call_to,
    const char* call_de, bool is_r, int rst, int serial, const char* grid6)
{
    if (msg == NULL || call_to == NULL || call_de == NULL || grid6 == NULL)
    {
        return FTX_MESSAGE_RC_ERROR_TYPE;
    }

    // From WSJT-X `lib/77bit/packjt77.f90:1402` [v2.7.0] --
    //   `if(nx.lt.520001 .or. nx.gt.594095) return`
    // Der Austausch ist EINE Zahl: Rapport mal 10000 plus Nummer.
    // Daraus folgen beide Grenzen.
    if (rst < 52 || rst > 59) { return FTX_MESSAGE_RC_ERROR_TYPE; }
    if (serial < 1 || serial > 4095) { return FTX_MESSAGE_RC_ERROR_TYPE; }

    uint32_t igrid6 = 0;
    if (!from_grid6(grid6, &igrid6))
    {
        return FTX_MESSAGE_RC_ERROR_GRID;
    }

    // Beide Rufzeichen werden gehasht UND gemerkt -- `save_callsign`
    // tut beides. Das Merken ist kein Nebeneffekt, sondern noetig:
    // die Gegenstation bekommt nur den Hash, und wer das eigene
    // Rufzeichen nicht in der Tabelle hat, liest die eigene Aussendung
    // im Rundlauf als `<...>`.
    uint32_t n22_de = 0;
    uint16_t n12_to = 0;
    if (!save_callsign(hash_if, call_to, NULL, &n12_to, NULL))
    {
        return FTX_MESSAGE_RC_ERROR_CALLSIGN1;
    }
    if (!save_callsign(hash_if, call_de, &n22_de, NULL, NULL))
    {
        return FTX_MESSAGE_RC_ERROR_CALLSIGN2;
    }

    // ── Die Falle an dieser Stelle (2026-11-04) ──────────────────────
    //
    // WSJT-X laesst den Austausch bis 594095 zu, das Feld traegt aber
    // nur elf Bit:
    //
    //   From WSJT-X `lib/77bit/packjt77.f90:1419-1420` [v2.7.0] --
    //     `iserial=mod(nx,10000)`
    //     `if(iserial.gt.2047) iserial=2047`
    //
    // Eine Nummer ueber 2047 wird also STILL auf 2047 gekappt, und die
    // Gegenstation traegt eine falsche Nummer ins Log. Das ist kein
    // Fehler dieses Ports, sondern die Grenze des Formats -- hier
    // steht sie wenigstens aufgeschrieben. Bei FT8 im UKW-Contest ist
    // sie praktisch unerreichbar (2047 QSOs in einer Betriebsart),
    // aber „praktisch unerreichbar" ist kein Grund, es zu verschweigen.
    uint32_t iserial = (uint32_t)serial;
    if (iserial > 2047u) { iserial = 2047u; }

    const uint32_t irpt = (uint32_t)(rst - 52);

    ftx_message_init(msg);
    int p = 0;
    put_bits(msg, p, 12, n12_to);               p += 12;
    put_bits(msg, p, 22, n22_de);               p += 22;
    put_bits(msg, p,  1, is_r ? 1u : 0u);       p +=  1;
    put_bits(msg, p,  3, irpt);                 p +=  3;
    put_bits(msg, p, 11, iserial);              p += 11;
    put_bits(msg, p, 25, igrid6);               p += 25;
    put_bits(msg, 74, 3, 5);                    // i3 = 5

    LOG(LOG_INFO, "Encoded EU VHF contest message [%s %s %s%d%04d %s]\n",
        call_to, call_de, is_r ? "R " : "", rst, (int)iserial, grid6);
    return FTX_MESSAGE_RC_OK;
}

// Der sechsstellige Locator aus 25 Bit.
//
// From WSJT-X `lib/77bit/packjt77.f90:1577-1607` [v2.7.0] --
//   `subroutine to_grid6(n,grid6,ok)`
//   `j1=n/(18*10*10*24*24)` ... `j6=n-j5*24`
//   `grid6(1:1)=char(j1+ichar('A'))` ... `grid6(6:6)=char(j6+ichar('A'))`
//
// Die Stellenwerte stehen rueckwaerts: Feld (18) x Feld (18) x Quadrat
// (10) x Quadrat (10) x Unterquadrat (24) x Unterquadrat (24). Der
// groesste gueltige Wert ist damit 18*18*10*10*24*24 - 1 = 18662399 --
// dieselbe Schranke, die WSJT-X in `unpack77` prueft.
//
// Gibt false, wenn eine Stelle ausserhalb ihres Bereichs liegt. Das
// kann nur bei einem verfaelschten Paket vorkommen; dann ist
// stehenbleiben richtig, nicht raten.
static bool to_grid6(uint32_t n, char* grid6)
{
    const uint32_t j1 = n / (18u * 10u * 10u * 24u * 24u);
    if (j1 > 17u) { return false; }
    n -= j1 * (18u * 10u * 10u * 24u * 24u);
    const uint32_t j2 = n / (10u * 10u * 24u * 24u);
    if (j2 > 17u) { return false; }
    n -= j2 * (10u * 10u * 24u * 24u);
    const uint32_t j3 = n / (10u * 24u * 24u);
    if (j3 > 9u) { return false; }
    n -= j3 * (10u * 24u * 24u);
    const uint32_t j4 = n / (24u * 24u);
    if (j4 > 9u) { return false; }
    n -= j4 * (24u * 24u);
    const uint32_t j5 = n / 24u;
    if (j5 > 23u) { return false; }
    const uint32_t j6 = n - j5 * 24u;
    if (j6 > 23u) { return false; }
    grid6[0] = (char)('A' + j1);
    grid6[1] = (char)('A' + j2);
    grid6[2] = (char)('0' + j3);
    grid6[3] = (char)('0' + j4);
    grid6[4] = (char)('A' + j5);
    grid6[5] = (char)('A' + j6);
    grid6[6] = '\0';
    return true;
}

ftx_message_rc_t ftx_message_decode_eu_vhf(const ftx_message_t* msg,
    ftx_callsign_hash_interface_t* hash_if, char* message,
    ftx_field_t field_types[FTX_MAX_MESSAGE_FIELDS])
{
    char call_1[14], call_2[14], grid6[7];

    // 12 + 22 + 1 + 3 + 11 + 25 Bit, gross-endig ab Bit 0 der Nutzlast.
    //
    // From WSJT-X `lib/77bit/packjt77.f90:597-598` [v2.7.0] --
    //   `read(c77,1060) n12,n22,ir,irpt,iserial,igrid6`
    //   `1060 format(b12,b22,b1,b3,b11,b25)`
    uint16_t n12 = ((uint16_t)msg->payload[0] << 4);
    n12 |= ((uint16_t)msg->payload[1] >> 4);

    uint32_t n22 = ((uint32_t)(msg->payload[1] & 0x0Fu) << 18);
    n22 |= ((uint32_t)msg->payload[2] << 10);
    n22 |= ((uint32_t)msg->payload[3] << 2);
    n22 |= ((uint32_t)msg->payload[4] >> 6);

    uint8_t ir = (msg->payload[4] >> 5) & 0x01u;

    uint8_t irpt = (msg->payload[4] >> 2) & 0x07u;

    uint16_t iserial = ((uint16_t)(msg->payload[4] & 0x03u) << 9);
    iserial |= ((uint16_t)msg->payload[5] << 1);
    iserial |= ((uint16_t)msg->payload[6] >> 7);

    uint32_t igrid6 = ((uint32_t)(msg->payload[6] & 0x7Fu) << 18);
    igrid6 |= ((uint32_t)msg->payload[7] << 10);
    igrid6 |= ((uint32_t)msg->payload[8] << 2);
    igrid6 |= ((uint32_t)msg->payload[9] >> 6);

    LOG(LOG_DEBUG, "decode_eu_vhf() n12=%d n22=%d ir=%d irpt=%d iserial=%d igrid6=%d\n",
        n12, n22, ir, irpt, iserial, igrid6);

    // WSJT-X prueft die Schranke VOR allem anderen und steigt aus
    // (`unpk77_success=.false.; return`). Ein Paket mit unmoeglichem
    // Locator ist verfaelscht; eine halbe Zeile daraus waere schlimmer
    // als keine.
    if (!to_grid6(igrid6, grid6))
    {
        return FTX_MESSAGE_RC_ERROR_GRID;
    }

    // BEIDE Rufzeichen stehen nur als Hash im Paket -- 12 Bit und 22
    // Bit. Ohne Eintrag in der Tabelle setzt lookup_callsign "<...>",
    // genau wie WSJT-X. Das ist kein Fehler, sondern alles, was
    // gesendet wurde.
    lookup_callsign(hash_if, FTX_CALLSIGN_HASH_12_BITS, n12, call_1);
    field_types[0] = FTX_FIELD_CALL;
    lookup_callsign(hash_if, FTX_CALLSIGN_HASH_22_BITS, n22, call_2);
    field_types[1] = FTX_FIELD_CALL;

    // Der Rapport ist KEIN dB-Wert: 52 + irpt, also 52..59. Im Contest
    // wird faktisch immer 59 gegeben, aber die drei Bit koennen auch
    // weniger tragen.
    //
    // From WSJT-X `lib/77bit/packjt77.f90:605-607` [v2.7.0] --
    //   `nrs=52+irpt`
    //   `write(cexch,1022) nrs,iserial`
    //   `1022 format(i2,i4.4)`
    const uint32_t nrs = 52u + (uint32_t)irpt;

    char* p = message;
    p = append_string(p, call_1);
    p = append_string(p, " ");
    p = append_string(p, call_2);
    p = append_string(p, ir ? " R " : " ");
    // Zwei Stellen Rapport (52..59 ist immer zweistellig), dann vier
    // Stellen laufende Nummer mit fuehrenden Nullen -- zusammen die
    // sechs Ziffern, die im Contest als ein Block gelesen werden
    // ("590003").
    *p++ = (char)('0' + ((nrs / 10u) % 10u));
    *p++ = (char)('0' + (nrs % 10u));
    *p++ = (char)('0' + ((iserial / 1000u) % 10u));
    *p++ = (char)('0' + ((iserial / 100u) % 10u));
    *p++ = (char)('0' + ((iserial / 10u) % 10u));
    *p++ = (char)('0' + (iserial % 10u));
    *p++ = ' ';
    *p = '\0';
    p = append_string(p, grid6);
    field_types[2] = FTX_FIELD_GRID;

    LOG(LOG_INFO, "Decoded EU VHF contest message [%s]\n", message);
    return FTX_MESSAGE_RC_OK;
}

ftx_message_rc_t ftx_message_decode_dxpedition(const ftx_message_t* msg,
    ftx_callsign_hash_interface_t* hash_if, char* message,
    ftx_field_t field_types[FTX_MAX_MESSAGE_FIELDS])
{
    char call_1[14], call_2[14], call_3[14];

    // 28 + 28 + 10 + 5 Bit, gross-endig ab Bit 0 der Nutzlast.
    uint32_t n28a = ((uint32_t)msg->payload[0] << 20);
    n28a |= ((uint32_t)msg->payload[1] << 12);
    n28a |= ((uint32_t)msg->payload[2] << 4);
    n28a |= ((uint32_t)msg->payload[3] >> 4);

    uint32_t n28b = ((uint32_t)(msg->payload[3] & 0x0Fu) << 24);
    n28b |= ((uint32_t)msg->payload[4] << 16);
    n28b |= ((uint32_t)msg->payload[5] << 8);
    n28b |= ((uint32_t)msg->payload[6]);

    uint16_t n10 = ((uint16_t)msg->payload[7] << 2);
    n10 |= ((uint16_t)msg->payload[8] >> 6);

    uint8_t n5 = (msg->payload[8] >> 1) & 0x1Fu;

    LOG(LOG_DEBUG, "decode_dxpedition() n28a=%d n28b=%d n10=%d n5=%d\n",
        n28a, n28b, n10, n5);

    // Beide Rufzeichen sind Standardrufzeichen (i3 = 0 verhindert die
    // Sonderfaelle in unpack28, die es nur bei i3 = 1 gibt).
    ftx_field_t feld = FTX_FIELD_UNKNOWN;
    if (unpack28(n28a, 0, 0, hash_if, call_1, &feld) < 0)
    {
        return FTX_MESSAGE_RC_ERROR_CALLSIGN1;
    }
    field_types[0] = feld;
    if (unpack28(n28b, 0, 0, hash_if, call_2, &feld) < 0)
    {
        return FTX_MESSAGE_RC_ERROR_CALLSIGN2;
    }
    field_types[1] = feld;

    // Der Fox: nur als 10-Bit-Hash im Paket. lookup_callsign setzt
    // "<...>", wenn er nicht bekannt ist -- genau wie WSJT-X.
    lookup_callsign(hash_if, FTX_CALLSIGN_HASH_10_BITS, n10, call_3);
    field_types[2] = FTX_FIELD_CALL;

    int irpt = 2 * (int)n5 - 30;

    char* p = message;
    p = append_string(p, call_1);
    p = append_string(p, " RR73; ");
    p = append_string(p, call_2);
    p = append_string(p, " ");
    p = append_string(p, call_3);
    p = append_string(p, " ");
    if (irpt >= 0)
    {
        *p++ = '+';
    }
    else
    {
        *p++ = '-';
        irpt = -irpt;
    }
    // Zwei Stellen mit fuehrender Null, wie WSJT-X (format i3.2).
    *p++ = (char)('0' + ((irpt / 10) % 10));
    *p++ = (char)('0' + (irpt % 10));
    *p = '\0';

    LOG(LOG_INFO, "Decoded DXpedition message [%s]\n", message);
    return FTX_MESSAGE_RC_OK;
}

// non-standard messages, code originally by KD8CEC
ftx_message_rc_t ftx_message_decode_nonstd(const ftx_message_t* msg, ftx_callsign_hash_interface_t* hash_if,
    char* call_to, char* call_de, char* extra, ftx_field_t field_types[FTX_MAX_MESSAGE_FIELDS])
{
    uint16_t n12, iflip, nrpt, icq;
    uint64_t n58;
    n12 = (msg->payload[0] << 4);  // 11 ~ 4 : 8
    n12 |= (msg->payload[1] >> 4); // 3 ~ 0  : 12

    n58 = ((uint64_t)(msg->payload[1] & 0x0Fu) << 54); // 57 ~ 54 : 4
    n58 |= ((uint64_t)msg->payload[2] << 46);          // 53 ~ 46 : 12
    n58 |= ((uint64_t)msg->payload[3] << 38);          // 45 ~ 38 : 12
    n58 |= ((uint64_t)msg->payload[4] << 30);          // 37 ~ 30 : 12
    n58 |= ((uint64_t)msg->payload[5] << 22);          // 29 ~ 22 : 12
    n58 |= ((uint64_t)msg->payload[6] << 14);          // 21 ~ 14 : 12
    n58 |= ((uint64_t)msg->payload[7] << 6);           // 13 ~ 6  : 12
    n58 |= ((uint64_t)msg->payload[8] >> 2);           // 5 ~ 0   : 765432 10

    iflip = (msg->payload[8] >> 1) & 0x01u; // 76543210
    nrpt = ((msg->payload[8] & 0x01u) << 1);
    nrpt |= (msg->payload[9] >> 7); // 76543210
    icq = ((msg->payload[9] >> 6) & 0x01u);

    // Extract i3 (bits 74..76)
    uint8_t i3 = (msg->payload[9] >> 3) & 0x07u;
    LOG(LOG_DEBUG, "decode_nonstd() n12=%04x n58=%08llx iflip=%d nrpt=%d icq=%d i3=%d\n", n12, n58, iflip, nrpt, icq, i3);

    // Decode one of the calls from 58 bit encoded string
    char call_decoded[14];
    unpack58(n58, hash_if, call_decoded);

    // Decode the other call from hash lookup table
    char call_3[14];
    lookup_callsign(hash_if, FTX_CALLSIGN_HASH_12_BITS, n12, call_3);

    // Possibly flip them around
    char* call_1 = (iflip) ? call_decoded : call_3;
    char* call_2 = (iflip) ? call_3 : call_decoded;

    if (icq == 0)
    {
        strcpy(call_to, call_1);
        field_types[0] = FTX_FIELD_CALL;
        if (nrpt == 1)
        {
            strcpy(extra, "RRR");
            field_types[2] = FTX_FIELD_TOKEN;
        }
        else if (nrpt == 2)
        {
            strcpy(extra, "RR73");
            field_types[2] = FTX_FIELD_TOKEN;
        }
        else if (nrpt == 3)
        {
            strcpy(extra, "73");
            field_types[2] = FTX_FIELD_TOKEN;
        }
        else
        {
            extra[0] = '\0';
            field_types[2] = FTX_FIELD_NONE;
        }
    }
    else
    {
        strcpy(call_to, "CQ");
        extra[0] = '\0';
        field_types[0] = FTX_FIELD_TOKEN;
        field_types[2] = FTX_FIELD_NONE;
    }
    strcpy(call_de, call_2);
    field_types[1] = FTX_FIELD_CALL;
    LOG(LOG_INFO, "Decoded non-standard (type %d) message [%s] [%s] [%s]\n", i3, call_to, call_de, extra);
    return FTX_MESSAGE_RC_OK;
}

void ftx_message_decode_free(const ftx_message_t* msg, char* text)
{
    uint8_t b71[9];

    ftx_message_decode_telemetry(msg, b71);

    char c14[14];
    c14[13] = 0;
    for (int idx = 12; idx >= 0; --idx)
    {
        // Divide the long integer in b71 by 42
        uint16_t rem = 0;
        for (int i = 0; i < 9; ++i)
        {
            rem = (rem << 8) | b71[i];
            b71[i] = rem / 42;
            rem = rem % 42;
        }
        c14[idx] = charn(rem, FT8_CHAR_TABLE_FULL);
    }

    strcpy(text, trim(c14));
}

void ftx_message_decode_telemetry_hex(const ftx_message_t* msg, char* telemetry_hex)
{
    uint8_t b71[9];

    ftx_message_decode_telemetry(msg, b71);

    // Convert b71 to hexadecimal string
    for (int i = 0; i < 9; ++i)
    {
        uint8_t nibble1 = (b71[i] >> 4);
        uint8_t nibble2 = (b71[i] & 0x0Fu);
        char c1 = (nibble1 > 9) ? (nibble1 - 10 + 'A') : nibble1 + '0';
        char c2 = (nibble2 > 9) ? (nibble2 - 10 + 'A') : nibble2 + '0';
        telemetry_hex[i * 2] = c1;
        telemetry_hex[i * 2 + 1] = c2;
    }

    telemetry_hex[18] = '\0';
}

void ftx_message_decode_telemetry(const ftx_message_t* msg, uint8_t* telemetry)
{
    // Shift bits in payload right by 1 bit to right-align the data
    uint8_t carry = 0;
    for (int i = 0; i < 9; ++i)
    {
        telemetry[i] = (carry << 7) | (msg->payload[i] >> 1);
        carry = (msg->payload[i] & 0x01u);
    }
}

#ifdef FTX_DEBUG_PRINT
#include <stdio.h>

void ftx_message_print(ftx_message_t* msg)
{
    printf("[");
    for (int i = 0; i < FTX_PAYLOAD_LENGTH_BYTES; ++i)
    {
        if (i > 0)
            printf(" ");
        printf("%02x", msg->payload[i]);
    }
    printf("]");
}
#endif

/////////////////////////////////////////////////////////// Static functions /////////////////////////////////////////////////////////////////

static void add_brackets(char* result, const char* original, int length)
{
    result[0] = '<';
    memcpy(result + 1, original, length);
    result[length + 1] = '>';
    result[length + 2] = '\0';
}

// Longpath-Zusatz (2026-11-04): `save_callsign` ist upstream static.
// MSK144 muss Rufzeichen ablegen, bevor eine Nachricht da ist --
// warum, steht an der Deklaration in message.h.
bool ftx_message_save_callsign(ftx_callsign_hash_interface_t* hash_if, const char* callsign)
{
    if (hash_if == NULL || callsign == NULL)
        return false;
    return save_callsign(hash_if, callsign, NULL, NULL, NULL);
}

static bool save_callsign(const ftx_callsign_hash_interface_t* hash_if, const char* callsign, uint32_t* n22_out, uint16_t* n12_out, uint16_t* n10_out)
{
    uint64_t n58 = 0;
    int i = 0;
    while (callsign[i] != '\0' && i < 11)
    {
        int j = nchar(callsign[i], FT8_CHAR_TABLE_ALPHANUM_SPACE_SLASH);
        if (j < 0)
            return false; // hash error (wrong character set)
        n58 = (38 * n58) + j;
        i++;
    }
    // pretend to have trailing whitespace (with j=0, index of ' ')
    while (i < 11)
    {
        n58 = (38 * n58);
        i++;
    }

    uint32_t n22 = ((47055833459ull * n58) >> (64 - 22)) & (0x3FFFFFul);
    uint32_t n12 = n22 >> 10;
    uint32_t n10 = n22 >> 12;
    LOG(LOG_DEBUG, "save_callsign('%s') = [n22=%d, n12=%d, n10=%d]\n", callsign, n22, n12, n10);

    if (n22_out != NULL)
        *n22_out = n22;
    if (n12_out != NULL)
        *n12_out = n12;
    if (n10_out != NULL)
        *n10_out = n10;

    if (hash_if != NULL)
        hash_if->save_hash(callsign, n22);

    return true;
}

static bool lookup_callsign(const ftx_callsign_hash_interface_t* hash_if, ftx_callsign_hash_type_t hash_type, uint32_t hash, char* callsign)
{
    char c11[12];

    bool found;
    if (hash_if != NULL)
        found = hash_if->lookup_hash(hash_type, hash, c11);
    else
        found = false;

    if (!found)
    {
        strcpy(callsign, "<...>");
    }
    else
    {
        add_brackets(callsign, c11, strlen(c11));
    }
    LOG(LOG_DEBUG, "lookup_callsign(n%s=%d) = '%s'\n", (hash_type == FTX_CALLSIGN_HASH_22_BITS ? "22" : (hash_type == FTX_CALLSIGN_HASH_12_BITS ? "12" : "10")), hash, callsign);
    return found;
}

int32_t pack_basecall(const char* callsign, int length)
{
    if (length > 2)
    {
        // Attempt to pack a standard callsign, if fail, revert to hashed callsign
        char c6[6] = { ' ', ' ', ' ', ' ', ' ', ' ' };

        // Copy callsign to 6 character buffer
        if (starts_with(callsign, "3DA0") && (length > 4) && (length <= 7))
        {
            // Work-around for Swaziland prefix: 3DA0XYZ -> 3D0XYZ
            memcpy(c6, "3D0", 3);
            memcpy(c6 + 3, callsign + 4, length - 4);
        }
        else if (starts_with(callsign, "3X") && is_letter(callsign[2]) && length <= 7)
        {
            // Work-around for Guinea prefixes: 3XA0XYZ -> QA0XYZ
            memcpy(c6, "Q", 1);
            memcpy(c6 + 1, callsign + 2, length - 2);
        }
        else
        {
            // Check the position of callsign digit and make a right-aligned copy into c6
            if (is_digit(callsign[2]) && length <= 6)
            {
                // AB0XYZ
                memcpy(c6, callsign, length);
            }
            else if (is_digit(callsign[1]) && length <= 5)
            {
                // A0XYZ -> " A0XYZ"
                memcpy(c6 + 1, callsign, length);
            }
        }

        // Check for standard callsign
        int i0 = nchar(c6[0], FT8_CHAR_TABLE_ALPHANUM_SPACE);
        int i1 = nchar(c6[1], FT8_CHAR_TABLE_ALPHANUM);
        int i2 = nchar(c6[2], FT8_CHAR_TABLE_NUMERIC);
        int i3 = nchar(c6[3], FT8_CHAR_TABLE_LETTERS_SPACE);
        int i4 = nchar(c6[4], FT8_CHAR_TABLE_LETTERS_SPACE);
        int i5 = nchar(c6[5], FT8_CHAR_TABLE_LETTERS_SPACE);
        if ((i0 >= 0) && (i1 >= 0) && (i2 >= 0) && (i3 >= 0) && (i4 >= 0) && (i5 >= 0))
        {
            // This is a standard callsign
            LOG(LOG_DEBUG, "Encoding basecall [%.6s]\n", c6);
            int32_t n = i0;
            n = n * 36 + i1;
            n = n * 10 + i2;
            n = n * 27 + i3;
            n = n * 27 + i4;
            n = n * 27 + i5;

            return n; // Standard callsign
        }
    }
    return -1;
}

// returns the numeric value if it matches CQ_nnn or CQ_a[bcd], otherwise -1
static int parse_cq_modifier(const char* string)
{
    int nnum = 0, nlet = 0;

    // encode CQ_nnn or CQ_a[bcd]
    int m = 0;
    for (int i = 3; i < 8; ++i) {
        if (!string[i] || is_space(string[i]))
            break;
        else if (is_digit(string[i]))
            ++nnum;
        else if (is_letter(string[i])) {
            ++nlet;
            m = 27 * m + (string[i] - 'A' + 1);
        } else {
            // non-digit non-letter characters (such as '/') are not allowed
            return -1;
        }
    }
    LOG(LOG_DEBUG, "CQ_nnn/CQ_a[bcd] '%s' %d/%d\n", string, nnum, nlet);
    if (nnum == 3 && nlet == 0) {
        LOG(LOG_DEBUG, "CQ_nnn detected: %d\n", atoi(string + 3));
        return atoi(string + 3);
    }
    else if (nnum == 0 && nlet <= 4) {
        LOG(LOG_DEBUG, "CQ_a[bcd] detected: m %d\n", m);
        return 1000 + m;
    }
    return -1; // not a special CQ
}

static int32_t pack28(const char* callsign, const ftx_callsign_hash_interface_t* hash_if, uint8_t* ip)
{
    LOG(LOG_DEBUG, "pack28() callsign [%s]\n", callsign);
    *ip = 0;

    // Check for special tokens first
    if (equals(callsign, "DE"))
        return 0;
    if (equals(callsign, "QRZ"))
        return 1;
    if (equals(callsign, "CQ"))
        return 2;

    int length = strlen(callsign);
    LOG(LOG_DEBUG, "Callsign length = %d\n", length);

    if (starts_with(callsign, "CQ ") && length < 8)
    {
        int v = parse_cq_modifier(callsign);
        if (v < 0) {
            LOG(LOG_WARN, "CQ_nnn/CQ_a[bcd] '%s' not allowed\n", callsign);
            return -1;
        }
        return 3 + v;
    }

    // Detect /R and /P suffix for basecall check
    int length_base = length;
    if (ends_with(callsign, "/P") || ends_with(callsign, "/R"))
    {
        LOG(LOG_DEBUG, "Suffix /P or /R detected\n");
        *ip = 1;
        length_base = length - 2;
    }

    int32_t n28 = pack_basecall(callsign, length_base);
    if (n28 >= 0)
    {
        // Callsign can be encoded as a standard basecall with optional /P or /R suffix
        if (!save_callsign(hash_if, callsign, NULL, NULL, NULL))
            return -1;                          // Error (some problem with callsign contents)
        return NTOKENS + MAX22 + (uint32_t)n28; // Standard callsign
    }

    if ((length >= 3) && (length <= 11))
    {
        // Treat this as a nonstandard callsign: compute its 22-bit hash
        LOG(LOG_DEBUG, "Encoding '%s' as non-standard callsign\n", callsign);
        uint32_t n22;
        if (!save_callsign(hash_if, callsign, &n22, NULL, NULL)) {
            LOG(LOG_DEBUG, "   Failed to save '%s'\n", callsign);
            return -1; // Error (some problem with callsign contents)
        }
        *ip = 0;
        return NTOKENS + n22; // 22-bit hashed callsign
    }

    return -1; // Error
}

static int unpack28(uint32_t n28, uint8_t ip, uint8_t i3, const ftx_callsign_hash_interface_t* hash_if, char* result, ftx_field_t* field_type)
{
    LOG(LOG_DEBUG, "unpack28() n28=%d i3=%d\n", n28, i3);
    // Check for special tokens DE, QRZ, CQ, CQ nnn, CQ a[bcd]
    if (n28 < NTOKENS)
    {
        if (n28 <= 2u)
        {
            if (n28 == 0)
            {
                strcpy(result, "DE");
                *field_type = FTX_FIELD_TOKEN;
            }
            else if (n28 == 1)
            {
                strcpy(result, "QRZ");
                *field_type = FTX_FIELD_TOKEN;
            }
            else
            { /* if (n28 == 2) */
                strcpy(result, "CQ");
                *field_type = FTX_FIELD_TOKEN;
            }
            return 0; // Success
        }
        if (n28 <= 1002u)
        {
            // CQ nnn with 3 digits
            strcpy(result, "CQ ");
            int_to_dd(result + 3, n28 - 3, 3, false);
            *field_type = FTX_FIELD_TOKEN_WITH_ARG;
            return 0; // Success
        }
        if (n28 <= 532443ul)
        {
            // CQ ABCD with 4 alphanumeric symbols
            uint32_t n = n28 - 1003u;
            char aaaa[5];

            aaaa[4] = '\0';
            for (int i = 3; /* no condition */; --i)
            {
                aaaa[i] = charn(n % 27u, FT8_CHAR_TABLE_LETTERS_SPACE);
                if (i == 0)
                    break;
                n /= 27u;
            }

            strcpy(result, "CQ ");
            strcat(result, trim_front(aaaa, ' '));
            *field_type = FTX_FIELD_TOKEN_WITH_ARG;
            return 0; // Success
        }
        // unspecified
        return -1;
    }

    n28 = n28 - NTOKENS;
    if (n28 < MAX22)
    {
        // This is a 22-bit hash of a result
        lookup_callsign(hash_if, FTX_CALLSIGN_HASH_22_BITS, n28, result);
        *field_type = FTX_FIELD_CALL;
        return 0; // Success
    }

    // Standard callsign
    uint32_t n = n28 - MAX22;

    char callsign[7];
    callsign[6] = '\0';
    callsign[5] = charn(n % 27, FT8_CHAR_TABLE_LETTERS_SPACE);
    n /= 27;
    callsign[4] = charn(n % 27, FT8_CHAR_TABLE_LETTERS_SPACE);
    n /= 27;
    callsign[3] = charn(n % 27, FT8_CHAR_TABLE_LETTERS_SPACE);
    n /= 27;
    callsign[2] = charn(n % 10, FT8_CHAR_TABLE_NUMERIC);
    n /= 10;
    callsign[1] = charn(n % 36, FT8_CHAR_TABLE_ALPHANUM);
    n /= 36;
    callsign[0] = charn(n % 37, FT8_CHAR_TABLE_ALPHANUM_SPACE);

    // Copy callsign to 6 character buffer
    if (starts_with(callsign, "3D0") && !is_space(callsign[3]))
    {
        // Work-around for Swaziland prefix: 3D0XYZ -> 3DA0XYZ
        memcpy(result, "3DA0", 4);
        trim_copy(result + 4, callsign + 3);
    }
    else if ((callsign[0] == 'Q') && is_letter(callsign[1]))
    {
        // Work-around for Guinea prefixes: QA0XYZ -> 3XA0XYZ
        memcpy(result, "3X", 2);
        trim_copy(result + 2, callsign + 1);
    }
    else
    {
        // Skip trailing and leading whitespace in case of a short callsign
        trim_copy(result, callsign);
    }

    int length = strlen(result);
    if (length < 3)
        return -1; // Callsign too short

    // Check if we should append /R or /P suffix
    if (ip != 0)
    {
        if (i3 == 1)
            strcat(result, "/R");
        else if (i3 == 2)
            strcat(result, "/P");
        else
            return -2;
    }

    // Save the result to hash table
    save_callsign(hash_if, result, NULL, NULL, NULL);

    *field_type = FTX_FIELD_CALL;
    return 0; // Success
}

static bool pack58(const ftx_callsign_hash_interface_t* hash_if, const char* callsign, uint64_t* n58)
{
    // Decode one of the calls from 58 bit encoded string
    const char* src = callsign;
    if (*src == '<')
        src++;
    int length = 0;
    uint64_t result = 0;
    char c11[12];
    while (*src != '\0' && *src != '<' && (length < 11))
    {
        c11[length] = *src;
        int j = nchar(*src, FT8_CHAR_TABLE_ALPHANUM_SPACE_SLASH);
        if (j < 0)
            return false;
        result = (result * 38) + j;
        src++;
        length++;
    }
    c11[length] = '\0';

    if (!save_callsign(hash_if, c11, NULL, NULL, NULL))
        return false;

    *n58 = result;
    LOG(LOG_DEBUG, "pack58('%s')=%016llx\n", callsign, *n58);
    return true;
}

static bool unpack58(uint64_t n58, const ftx_callsign_hash_interface_t* hash_if, char* callsign)
{
    // Decode one of the calls from 58 bit encoded string
    char c11[12];
    c11[11] = '\0';
    uint64_t n58_backup = n58;
    for (int i = 10; /* no condition */; --i)
    {
        c11[i] = charn(n58 % 38, FT8_CHAR_TABLE_ALPHANUM_SPACE_SLASH);
        if (i == 0)
            break;
        n58 /= 38;
    }
    // The decoded string will be right-aligned, so trim all whitespace (also from back just in case)
    trim_copy(callsign, c11);

    LOG(LOG_DEBUG, "unpack58(%016llx)=%s\n", n58_backup, callsign);

    // Save the decoded call in a hash table for later
    if (strlen(callsign) >= 3)
        return save_callsign(hash_if, callsign, NULL, NULL, NULL);

    return false;
}

static uint16_t packgrid(const char* grid4)
{
    if (grid4 == 0 || grid4[0] == '\0')
    {
        // Two callsigns only, no report/grid
        return MAXGRID4 + 1;
    }

    // Take care of special cases
    if (equals(grid4, "RRR"))
        return MAXGRID4 + 2;
    if (equals(grid4, "RR73"))
        return MAXGRID4 + 3;
    if (equals(grid4, "73"))
        return MAXGRID4 + 4;

    // TODO: Check for "R " prefix before a 4 letter grid

    // Check for standard 4 letter grid
    if (in_range(grid4[0], 'A', 'R') && in_range(grid4[1], 'A', 'R') && is_digit(grid4[2]) && is_digit(grid4[3]))
    {
        uint16_t igrid4 = (grid4[0] - 'A');
        igrid4 = igrid4 * 18 + (grid4[1] - 'A');
        igrid4 = igrid4 * 10 + (grid4[2] - '0');
        igrid4 = igrid4 * 10 + (grid4[3] - '0');
        return igrid4;
    }

    // Parse report: +dd / -dd / R+dd / R-dd
    // TODO: check the range of dd
    if (grid4[0] == 'R')
    {
        int dd = dd_to_int(grid4 + 1, 3);
        uint16_t irpt = 35 + dd;
        return (MAXGRID4 + irpt) | 0x8000; // ir = 1
    }
    else
    {
        int dd = dd_to_int(grid4, 3);
        uint16_t irpt = 35 + dd;
        return (MAXGRID4 + irpt); // ir = 0
    }

    return MAXGRID4 + 1;
}

static int unpackgrid(uint16_t igrid4, uint8_t ir, char* extra, ftx_field_t* extra_field_type)
{
    char* dst = extra;

    if (igrid4 <= MAXGRID4)
    {
        // Extract 4 symbol grid locator
        if (ir > 0)
        {
            // In case of ir=1 add an "R " before grid
            dst = stpcpy(dst, "R ");
        }

        uint16_t n = igrid4;
        dst[4] = '\0';
        dst[3] = '0' + (n % 10); // 0..9
        n /= 10;
        dst[2] = '0' + (n % 10); // 0..9
        n /= 10;
        dst[1] = 'A' + (n % 18); // A..R
        n /= 18;
        dst[0] = 'A' + (n % 18); // A..R
                                 // if (ir > 0 && strncmp(call_to, "CQ", 2) == 0) return -1;
        *extra_field_type = FTX_FIELD_GRID;
    }
    else
    {
        // Extract report
        int irpt = igrid4 - MAXGRID4;

        // Check special cases first (irpt > 0 always)
        switch (irpt)
        {
        case 1:
            dst[0] = '\0';
            *extra_field_type = FTX_FIELD_NONE;
            break;
        case 2:
            strcpy(dst, "RRR");
            *extra_field_type = FTX_FIELD_TOKEN;
            break;
        case 3:
            strcpy(dst, "RR73");
            *extra_field_type = FTX_FIELD_TOKEN;
            break;
        case 4:
            strcpy(dst, "73");
            *extra_field_type = FTX_FIELD_TOKEN;
            break;
        default:
            // Extract signal report as a two digit number with a + or - sign
            if (ir > 0)
                *dst++ = 'R'; // Add "R" before report
            int_to_dd(dst, irpt - 35, 2, true);
            *extra_field_type = FTX_FIELD_RST;
            break;
        }
        // if (irpt >= 2 && strncmp(call_to, "CQ", 2) == 0) return -1;
    }

    return 0;
}
