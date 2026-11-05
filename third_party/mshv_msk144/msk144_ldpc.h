/* The algorithms, source code, look-and-feel of WSJT-X and related
 * programs, and protocol specifications for the modes FSK441, FT8, JT4,
 * JT6M, JT9, JT65, JTMS, QRA64, ISCAT, MSK144, are Copyright © 2001-2017
 * by one or more of the following authors: Joseph Taylor, K1JT; Bill
 * Somerville, G4WJS; Steven Franke, K9AN; Nico Palermo, IV3NWV; Greg Beam,
 * KI7MT; Michael Black, W9MDB; Edson Pereira, PY2SDR; Philip Karn, KA9Q;
 * and other members of the WSJT Development Group.
 *
 * MSHV MSK144/40 Generator
 * Rewritten into C++ and modified by Hrisimir Hristov, LZ2HV 2015-2017
 * May be used under the terms of the GNU General Public License (GPL)
 */
// =================================================================
// third_party/mshv_msk144/msk144_ldpc.h  (Longpath)
// =================================================================
//
// MSK144s LDPC-Dekoder und -Kodierer, aus MSHVs `GenMsk`
// (`HvMsPlayer/libsound/HvGenMsk/genmesage_msk.{h,cpp}` [2.76.7])
// herausgeloest.
//
// ── Was hier liegt ──────────────────────────────────────────────────
//
// Die drei LDPC-Dekoder und ihre Kodierer. Das ist das Nadeloehr
// jeder MSK144-Zeile: davor stehen Suche, Takt und Entzerrer, danach
// nur noch das Auspacken.
//
// | | Code | wofuer |
// | --- | --- | --- |
// | `bpdecode128_90` / `encode_128_90` | (128,90) | der heutige Weg, 77 Nutzbits + 13 CRC |
// | `bpdecode144` / `encode_msk144` | (128,80) | das alte Format ("MSKMS", `ss_msk144ms`) |
// | `bpdecode40` / `encode_msk40` | (32,16) | MSK40, Kurznachrichten fuer Rapporte |
//
// Dazu `crc13`/`chkcrc13a` (das Tor), `platanh` (die abgeschnittene
// Arkustangens-Kehrfunktion der Belief-Propagation), `hash`/
// `hash_msk40` (MSK40 sendet Rufzeichen nur als Streuwert) und die
// Wellenform-Erzeugung.
//
// ── Was hier NICHT liegt: die 77 Bit ────────────────────────────────
//
// MSHVs `GenMsk` haengt an `HvPackUnpackMsg/pack_unpack_msg{,77}` --
// **4043 Zeilen**, davon 2427 die 77-Bit-Schicht. Die hat Longpath
// schon: `third_party/ft8_lib/ft8/message.c`.
//
// Und das ist nicht bloss Verdopplung. Am 2026-11-04 wurde
// `message.c` um **Typ 5 (EU-VHF-Contest)** erweitert, weil dort
// jede Contest-Station still durchfiel. Eine zweite 77-Bit-Schicht
// haette diese Behebung nicht -- FT8 lese den Contest, MSK144 nicht,
// und niemand saehe, warum. Fuer einen 2-m-Contest ist das genau der
// Fall, der zaehlt.
//
// Darum ist die Pack-Schicht hier eine **Schnittstelle**
// (`Msk144Pack`). Longpath haengt sie in `src/core/` an ft8_lib --
// und damit an dieselbe Rufzeichen-Hashtabelle, die FT8 benutzt: ein
// auf FT8 gehoertes Rufzeichen hilft dann MSK144, seine Streuwerte
// aufzuloesen.
//
// Der Dekodierweg selbst braucht die Schnittstelle **nicht**: die
// drei `bpdecode*` ruefen keine einzige Pack-Methode. Erst das
// Auspacken danach tut es.
//
// =================================================================
// Modification history (Longpath):
//   2026-11-04 — Extracted from MSHV 2.76.7
//                 `HvMsPlayer/libsound/HvGenMsk/genmesage_msk.{h,cpp}`
//                 into a standalone class for Longpath by Martin
//                 Fischer (OE5SOS), AI-assisted via Anthropic Claude
//                 (Claude Code).
// =================================================================

#pragma once

#include <QString>

#include "msk144_decoder.h"

/// Die Pack-Schicht, die `Msk144Ldpc` von aussen bekommt.
///
/// MSHV hatte hier zwei eigene Klassen (`PackUnpackMsg` und
/// `PackUnpackMsg77`, zusammen 4043 Zeilen). Longpath haengt
/// stattdessen ft8_lib daran -- siehe Kopf.
class Msk144Pack
{
public:
    virtual ~Msk144Pack() = default;

    // ── die 77 Bit (heutiges Format) ────────────────────────────────

    /// `pack_unpack_msg77.cpp:initPackUnpack77` -- `f_dec_gen` ist
    /// upstream `dec=true gen=false`.
    virtual void initPackUnpack77(bool f_dec_gen) = 0;

    /// 77 Bit auspacken. **Die Naht zu ft8_lib.**
    virtual QString unpack77(bool* c77, bool& unpk77_success) = 0;

    /// 77 Bit packen; `i3`/`n3` kommen mit heraus.
    virtual void pack77(QString msg, int& i3, int& n3, bool* c77) = 0;

    /// Ein Rufzeichen fuer die Streuwerte merken.
    /// `pos`: 0=my 1=his 2=r1 3=r2.
    virtual void save_hash_call_my_his_r1_r2(QString call, int pos) = 0;

    /// Die gemerkten Rufzeichen verwerfen (vor dem Senden).
    virtual void reset_save_hash_calls_gen() = 0;

    /// Die beiden Rufzeichen der letzten ausgepackten Nachricht.
    virtual void c1_c2_rx_calls(QString& c1, QString& c2) = 0;

    // ── das alte 72-Bit-Format (MSKMS) ──────────────────────────────

    virtual QString unpackmsg144(int* dat, char& ident, QString& c1,
                                 QString& c2, bool f) = 0;
    virtual QString unpackmsg(int* dat, char& ident, bool msk144ms) = 0;
    virtual void packmsg(char* message, int* i4Msg6BitWords, int& itype,
                         bool msk144ms) = 0;
};

/// MSK144/MSK40: LDPC und Wellenform.
class Msk144Ldpc : public Msk144Nachrichten
{
public:
    /// `f_dec_gen`: upstream `dec=true gen=false`.
    explicit Msk144Ldpc(bool f_dec_gen);
    ~Msk144Ldpc() override;

    Msk144Ldpc(const Msk144Ldpc&) = delete;
    Msk144Ldpc& operator=(const Msk144Ldpc&) = delete;

    /// Ohne Pack-Schicht dekodiert der LDPC-Teil weiterhin -- nur
    /// das Auspacken danach bleibt leer.
    void setzePack(Msk144Pack* pack)
    {
        m_pack = pack;
        if (m_pack != nullptr) {
            // Upstream rief der Konstruktor das; hier kann er nicht,
            // weil die Pack-Schicht erst danach kommt.
            m_pack->initPackUnpack77(m_packDecGen);
        }
    }

    // ── Msk144Nachrichten ───────────────────────────────────────────

    void bpdecode144(double* llr, int maxiterations, char* decoded,
                     int& niterations) override;
    void bpdecode128_90(double* llr, int max_iterations, bool* decoded77,
                        int& nharderror) override;
    void bpdecode40(double* llr, int maxiterations, char* decoded,
                    int& niterations) override;
    void encode_msk40(char* message, char* codeword) override;
    QString unpackmsg144(int* dat, char& ident, QString& c1, QString& c2,
                         bool f) override;
    QString unpack77(bool* c77, bool& unpk77_success) override;
    void Get_C1_C2_RX_Calls(QString& c1, QString& c2) override;
    int hash_msk40(QString s) override;
    int hash(QString string, int len, int ihash) override;
    void save_hash_call_my_his_r1_r2(QString call, int pos) override;
    int genmsk(char* message, double samfac, int* i4tone, bool f_generate,
               int* t_iwave, double GEN_SAMPLE_RATE, double koef_srate,
               int ichk, int mode, bool msk144ms) override;

    // ── Die Kodierer (Sendeseite und Gegenprobe) ───────────────────

    void encode_msk144(char* message, char* codeword);
    void encode_128_90(bool* message77, bool* codeword);
    void chkcrc13a(bool* decoded, int& nbadcrc);
    short crc13(unsigned char const* data, int length);

    /// Was `genmsk` als Klartext ausgepackt hat.
    QString GetUnpackMsg() const { return s_unpack_msg; }

private:
    Msk144Pack* m_pack = nullptr;
    bool m_packDecGen = true;

    /// Die abgeschnittene Kehrfunktion von tanh -- der Kern jeder
    /// Belief-Propagation. Upstream `genmesage_msk.cpp:111`.
    void platanh(double x, double& y);

    void copy_char_ar(char* a, int a_beg, int a_end, char* b, int b_beg,
                      int b_odd);
    void copy_double_ar(double* a, int a_beg, int a_end, double* b,
                        int b_beg);
    QString RemWSpacesInside(QString s);

    /// Zwei Stringhelfer, upstream in MSHVs Pack-Klasse
    /// (`pack_msg.cpp:33/39`). Reine Stringarbeit -- mitgenommen,
    /// statt sie durch die Schnittstelle zu fuehren.
    QString qstr_beg_end(QString s_in, int b, int e);
    int index(QString in, char search);

    void genmsk144(int* i4, unsigned char* i8, int* itone, bool* c77,
                   bool msk144ms);
    QString genmsk40(QString msg, int ichk, int* itone, int& itype);

    // ── Zustand (genmesage_msk.h [2.76.7]) ─────────────────────────

    char gen40_[20][20] = {{0}};
    bool first_msk40_enc = true;
    double pp[12] = {0};
    bool first_msk144 = true;
    char gen144_[82][50] = {{0}};
    bool first_msk144_enc = true;
    bool gen144_v2_[95][43] = {{false}};  // N=128, K=90, M=N-K=38
    bool first_msk144_enc_v2 = true;
    QString s_unpack_msg;
    double twopi = 8.0 * atan(1.0);
};
