// =================================================================
// src/core/Msk144Pack77.h  (Longpath)
// =================================================================
//
// Die Naht zwischen MSK144 und Longpaths 77-Bit-Schicht.
//
// ── Warum es diese Datei gibt ───────────────────────────────────────
//
// MSK144s heutiges Format tragt **dieselben 77 Bit wie FT8**. Der
// Dekoder liest `i3` aus Bit 74-76 und `n3` aus 71-73 (siehe
// `third_party/mshv_msk144/msk144_decode.cpp`, der
// `bpdecode128_90`-Zweig) — genau wie
// `third_party/ft8_lib/ft8/message.c`.
//
// MSHV bringt dafür seine eigene Schicht mit:
// `HvPackUnpackMsg/pack_unpack_msg{,77}.{h,cpp}`, **4043 Zeilen**,
// davon 2427 für die 77 Bit. Die ist NICHT übernommen, und der Grund
// ist nicht Sparsamkeit:
//
// Am 2026-11-04 wurde `message.c` um **Typ 5 (EU-VHF-Contest)**
// erweitert, weil dort jede Contest-Station still durchfiel —
// upstream lief der Typ in den `default`-Zweig und die Zeile wurde
// verworfen. Eine zweite 77-Bit-Schicht im Haus hätte diese Behebung
// nicht. FT8 läse den Contest, MSK144 nicht, und niemand sähe,
// warum. Für einen 2-m-Contest, wo Meteorscatter der Weg über
// 1000 km ist, ist das genau der Fall, der zählt.
//
// ── Was dabei noch herausfällt ──────────────────────────────────────
//
// Beide Betriebsarten benutzen damit **dieselbe
// Rufzeichen-Hashtabelle** (`Ft8Rufzeichenspeicher`). MSK144 sendet
// Rufzeichen teils nur als 12- oder 22-Bit-Streuwert; ein Rufzeichen,
// das vorher auf FT8 im Klartext kam, löst MSK144 dann auf. Mit zwei
// getrennten Schichten wäre das nicht so.
//
// ── Was diese Klasse NICHT kann ─────────────────────────────────────
//
// Das **alte 72-Bit-Format** (MSHVs „MSKMS", `ss_msk144ms`). Das ist
// MSK144s eigenes, älteres Format und hat mit FT8 nichts zu tun;
// ft8_lib kennt es nicht. `unpackmsg144`, `unpackmsg` und `packmsg`
// melden darum „nicht aufgegangen". Der Dekoder nimmt diesen Weg nur,
// wenn `ss_msk144ms` gesetzt ist — im Normalbetrieb nie.
//
// =================================================================
// Modification history (Longpath):
//   2026-11-04 — Original for Longpath by Martin Fischer (OE5SOS),
//                 AI-assisted via Anthropic Claude (Claude Code).
// =================================================================

#pragma once

#include <QString>

#include "msk144_ldpc.h"

namespace Longpath {

/// MSK144s Pack-Schicht, gefüllt aus `ft8_lib`.
class Msk144Pack77 : public Msk144Pack
{
public:
    Msk144Pack77() = default;

    void initPackUnpack77(bool f_dec_gen) override;
    QString unpack77(bool* c77, bool& unpk77_success) override;
    void pack77(QString msg, int& i3, int& n3, bool* c77) override;
    void save_hash_call_my_his_r1_r2(QString call, int pos) override;
    void reset_save_hash_calls_gen() override;
    void c1_c2_rx_calls(QString& c1, QString& c2) override;

    // ── das alte 72-Bit-Format: nicht vorhanden, siehe Kopf ─────────

    QString unpackmsg144(int* dat, char& ident, QString& c1, QString& c2,
                         bool f) override;
    QString unpackmsg(int* dat, char& ident, bool msk144ms) override;
    void packmsg(char* message, int* i4Msg6BitWords, int& itype,
                 bool msk144ms) override;

private:
    /// Die beiden Rufzeichen der letzten ausgepackten Nachricht.
    QString m_c1;
    QString m_c2;
};

} // namespace Longpath
