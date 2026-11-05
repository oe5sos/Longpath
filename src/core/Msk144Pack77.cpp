// =================================================================
// src/core/Msk144Pack77.cpp  (Longpath)
// =================================================================
//
// Warum MSK144 Longpaths 77-Bit-Schicht benutzt und nicht MSHVs
// eigene: siehe Kopf von Msk144Pack77.h.
//
// =================================================================
// Modification history (Longpath):
//   2026-11-04 — Original for Longpath by Martin Fischer (OE5SOS),
//                 AI-assisted via Anthropic Claude (Claude Code).
// =================================================================

#include "Msk144Pack77.h"

#include "Ft8Rufzeichen.h"

extern "C" {
#include "ft8/message.h"
}

#include <cstring>

namespace Longpath {

namespace {

/// Die 77 Bit aus einem bool-Feld in ft8_libs zehn Byte legen,
/// höchstes Bit zuerst. Byte 9 trägt nur die oberen fünf Bit
/// (77 = 9*8 + 5); die unteren drei bleiben null.
void inPayload(const bool* c77, ftx_message_t* msg)
{
    std::memset(msg->payload, 0, sizeof(msg->payload));
    for (int i = 0; i < 77; ++i) {
        if (c77[i]) {
            msg->payload[i / 8] |= uint8_t(1u << (7 - (i % 8)));
        }
    }
    msg->hash = 0;
}

/// Und zurück.
void ausPayload(const ftx_message_t* msg, bool* c77)
{
    for (int i = 0; i < 77; ++i) {
        c77[i] = ((msg->payload[i / 8] >> (7 - (i % 8))) & 1u) != 0u;
    }
}

} // namespace

void Msk144Pack77::initPackUnpack77(bool f_dec_gen)
{
    // MSHVs `initPackUnpack77` baute dort die Streuwert-Tabellen auf
    // und merkte sich, ob gelesen oder gesendet wird. ft8_lib
    // braucht nichts davon: die Tabellen sind konstant, und die
    // Rufzeichen-Hashtabelle ist ein eigener, von FT8 geteilter
    // Speicher (`Ft8Rufzeichenspeicher`).
    Q_UNUSED(f_dec_gen)
}

QString Msk144Pack77::unpack77(bool* c77, bool& unpk77_success)
{
    unpk77_success = false;
    m_c1.clear();
    m_c2.clear();
    if (c77 == nullptr) { return QString(); }

    ftx_message_t msg{};
    inPayload(c77, &msg);

    // Die Rufzeichen-Hashtabelle ist DIESELBE, die FT8 benutzt.
    // Darum löst MSK144 einen 12- oder 22-Bit-Streuwert auf, wenn
    // dasselbe Rufzeichen vorher auf FT8 im Klartext kam.
    auto* hashIf =
        static_cast<ftx_callsign_hash_interface_t*>(ft8RufzeichenSchnittstelle());

    // Die beiden Rufzeichen holen wir aus dem Standard-Auspacker,
    // weil der sie getrennt liefert. Scheitert er (Freitext,
    // Telemetrie, Contest-Formate), bleibt der Text trotzdem
    // lesbar — `ftx_message_decode` unten kann mehr Typen.
    char callTo[32] = {0};
    char callDe[32] = {0};
    char extra[32] = {0};
    ftx_field_t felder[FTX_MAX_MESSAGE_FIELDS] = {};
    if (ftx_message_decode_std(&msg, hashIf, callTo, callDe, extra, felder)
        == FTX_MESSAGE_RC_OK) {
        m_c1 = QString::fromLatin1(callTo).trimmed();
        m_c2 = QString::fromLatin1(callDe).trimmed();
    }

    char text[FTX_MAX_MESSAGE_LENGTH] = {0};
    ftx_message_offsets_t offsets{};
    if (ftx_message_decode(&msg, hashIf, text, &offsets)
        != FTX_MESSAGE_RC_OK) {
        return QString();
    }

    const QString s = QString::fromLatin1(text).trimmed();
    if (s.isEmpty()) { return QString(); }

    unpk77_success = true;
    return s;
}

void Msk144Pack77::pack77(QString msg, int& i3, int& n3, bool* c77)
{
    i3 = -1;
    n3 = -1;
    if (c77 == nullptr) { return; }
    for (int i = 0; i < 77; ++i) { c77[i] = false; }

    ftx_message_t gepackt{};
    auto* hashIf =
        static_cast<ftx_callsign_hash_interface_t*>(ft8RufzeichenSchnittstelle());
    const QByteArray roh = msg.trimmed().toLatin1();
    if (ftx_message_encode(&gepackt, hashIf, roh.constData())
        != FTX_MESSAGE_RC_OK) {
        return;
    }

    ausPayload(&gepackt, c77);

    // `i3` steht in Bit 74-76, `n3` in 71-73 — dieselben Lagen, die
    // der Dekoder liest (`msk144_decode.cpp`, `bpdecode128_90`-Zweig).
    n3 = 4 * int(c77[71]) + 2 * int(c77[72]) + int(c77[73]);
    i3 = 4 * int(c77[74]) + 2 * int(c77[75]) + int(c77[76]);
}

void Msk144Pack77::save_hash_call_my_his_r1_r2(QString call, int pos)
{
    // `pos`: 0=mein 1=sein 2=r1 3=r2. Für die Hashtabelle ist die
    // Rolle gleichgültig — gemerkt wird das Rufzeichen.
    Q_UNUSED(pos)
    const QString c = call.trimmed().toUpper();
    if (c.isEmpty() || c.contains(QLatin1Char('<'))) { return; }

    // Über ft8_lib, nicht über `Ft8Rufzeichenspeicher::merke`
    // direkt: `merke` erwartet den n22 als Argument, und den rechnet
    // nur ft8_lib (`message.c:960`). Ihn hier ein zweites Mal
    // hinzuschreiben hieße, dass zwei Stellen auseinanderlaufen
    // können — und auseinandergelaufene Streuwerte heißen:
    // Rufzeichen bleibt `<...>`, und niemand sieht, warum.
    auto* hashIf =
        static_cast<ftx_callsign_hash_interface_t*>(ft8RufzeichenSchnittstelle());
    ftx_message_save_callsign(hashIf, c.toLatin1().constData());
}

void Msk144Pack77::reset_save_hash_calls_gen()
{
    // MSHV wirft hier vor dem Senden seine gemerkten Rufzeichen weg.
    // Longpath tut das NICHT: die Tabelle ist mit FT8 geteilt, und
    // sie zu leeren würde wegwerfen, was FT8 den Abend über gehört
    // hat. Ein alter Eintrag schadet nicht — ein Rufzeichen, das vor
    // einer Stunde im Klartext kam, ist dasselbe (siehe
    // Ft8Rufzeichen.h).
}

void Msk144Pack77::c1_c2_rx_calls(QString& c1, QString& c2)
{
    c1 = m_c1;
    c2 = m_c2;
}

// ── Das alte 72-Bit-Format: nicht vorhanden ──────────────────────
//
// MSHVs „MSKMS" hat mit FT8 nichts zu tun; ft8_lib kennt es nicht.
// Der Dekoder nimmt diesen Weg nur bei gesetztem `ss_msk144ms`, im
// Normalbetrieb also nie. Ein leeres Ergebnis heisst dort „nicht
// aufgegangen" — keine erfundene Zeile.

QString Msk144Pack77::unpackmsg144(int* dat, char& ident, QString& c1,
                                   QString& c2, bool f)
{
    Q_UNUSED(dat)
    Q_UNUSED(f)
    ident = ' ';
    c1.clear();
    c2.clear();
    return QString();
}

QString Msk144Pack77::unpackmsg(int* dat, char& ident, bool msk144ms)
{
    Q_UNUSED(dat)
    Q_UNUSED(msk144ms)
    ident = ' ';
    return QString();
}

void Msk144Pack77::packmsg(char* message, int* i4Msg6BitWords, int& itype,
                           bool msk144ms)
{
    Q_UNUSED(message)
    Q_UNUSED(i4Msg6BitWords)
    Q_UNUSED(msk144ms)
    itype = -1;
}

} // namespace Longpath
