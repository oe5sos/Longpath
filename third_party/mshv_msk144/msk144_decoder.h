/* The algorithms, source code, look-and-feel of WSJT-X and related
 * programs, and protocol specifications for the modes FSK441, FT8, JT4,
 * JT6M, JT9, JT65, JTMS, QRA64, ISCAT, MSK144, are Copyright © 2001-2017
 * by one or more of the following authors: Joseph Taylor, K1JT; Bill
 * Somerville, G4WJS; Steven Franke, K9AN; Nico Palermo, IV3NWV; Greg Beam,
 * KI7MT; Michael Black, W9MDB; Edson Pereira, PY2SDR; Philip Karn, KA9Q;
 * and other members of the WSJT Development Group.
 *
 * MSHV MSK144 Decoder
 * Rewritten into C++ and modified by Hrisimir Hristov, LZ2HV 2015-2017
 * May be used under the terms of the GNU General Public License (GPL)
 */
// =================================================================
// third_party/mshv_msk144/msk144_decoder.h  (Longpath)
// =================================================================
//
// Der MSK144-Dekoder als eigene Klasse -- herausgeloest aus MSHVs
// Sammelklasse `DecoderMs` (`HvDecoderMs/decoderms.h` [2.76.7], 1405
// Zeilen, 831 Deklarationen, an der alle MSHV-Dekoder haengen).
//
// ── Was die Klasse enthaelt, und warum genau das ────────────────────
//
// Gemessen am 2026-11-04, nicht geschaetzt:
//
// | | |
// | --- | --- |
// | Methoden in `decodermsk144.cpp` | **35** lebende (weitere 5 stehen upstream in Kommentarbloecken) |
// | davon ausserhalb definiert | **keine** |
// | Zustandsgroessen aus der Sammelklasse | **21** mit `s_`, dazu 30 ohne |
// | Helfer aus `PomAll` | **8** -- in `msk144_pom.h` |
// | FFT | **eine** Sorte -- in `msk144_fft.h` |
//
// ── Die drei Dinge, die hier anders sind als in MSHV ────────────────
//
// **1. Drei grosse Felder liegen auf dem Haufen.** `s_corrs`,
// `s_corrd` und `h_msk144_2` sind upstream je
// `double complex [524500]` -- feste Mitglieder der Sammelklasse, in
// Summe **25,2 MB**. Als Mitglieder dieser Klasse waere jedes Objekt
// 25 MB gross; eines davon auf dem Stapel wuerde jeden Faden sofort
// ueberlaufen lassen. Sie sind darum Zeiger, die der Konstruktor
// belegt. Der Rechencode bleibt dabei Wort fuer Wort gleich: er
// greift nur mit `[i]` zu, nie mit `sizeof` oder `&`.
//
// **2. Die drei Ausgaben sind virtuelle Methoden.** MSHV sendet an
// seine Oberflaeche:
//
//     emit EmitDecodetText(list, s_fopen, true);
//     emit EmitDecodetTextRxFreq(list, true, true);
//     emit EmitDecLinesPosToDisplay(count, pos, pos_ping, p_time);
//
// `emit` ist in Qt ein leeres Makro, `emit X(…)` also schon
// `this->X(…)`. Die drei sind hier virtuelle Methoden mit leerem
// Rumpf; Longpath haengt eine `Msk144Senke` daran. Damit bleibt der
// Dekodercode unveraendert und die Klasse braucht kein Q_OBJECT --
// kein moc in `third_party/`.
//
// **3. `f2a` ist Longpaths eigene FFT-Huelle.** Warum MSHVs `F2a`
// nicht uebernommen ist: Kopf von `msk144_fft.h` (207 MB statischer
// Speicher).
//
// Alles andere -- Namen, Reihenfolge, Typen, die Kommentare von
// LZ2HV -- steht wie upstream. Die Deklarationen sind aus
// `decoderms.h` [2.76.7] uebernommen, jede mit ihrer Zeilennummer.
//
// Herkunft im Ganzen: `MSK144-PROVENANCE.md`,
// `docs/attribution/MSHV-PROVENANCE.md`.
//
// =================================================================
// Modification history (Longpath):
//   2026-11-04 — Extracted from MSHV 2.76.7 `HvDecoderMs/decoderms.h`
//                 + `decodermsk144.cpp` into a standalone class for
//                 Longpath by Martin Fischer (OE5SOS), AI-assisted
//                 via Anthropic Claude (Claude Code).
// =================================================================

#pragma once

#include <QString>
#include <QStringList>

#include "mshv_complex.h"
#include "msk144_fft.h"
#include "msk144_pom.h"

/// decoderms.h:737 -- `#define MAX_RTD_DISP_DEC_COU 140`
/// ("max 140 lines for 30s and display_ms.h"). Upstream ein
/// `#define`; Longpaths Stilvorgabe verlangt `constexpr`.
static constexpr int MAX_RTD_DISP_DEC_COU = 140;

/// decoderms.h:733-735 -- die drei Groessen der MSK40-Gedaechtnisse.
/// `HASH_CALLS_COUNT` traegt upstream seine eigene Rechnung als
/// Kommentar: "for any case manualy HV-> 6 reserved
/// (6 + (RECENT_CALLS_COU*(RECENT_CALLS_COU-1)))".
static constexpr int RECENT_CALLS_COU = 6;
static constexpr int HASH_CALLS_COUNT = 36;
static constexpr int RECENT_SHMSGS_COU = 50;

/// Wohin der Dekoder meldet. Longpath haengt das an sein Applet; im
/// Pruefstand sammelt eine Attrappe die Zeilen ein.
///
/// Die drei Methoden sind MSHVs drei Signale, eins zu eins.
class Msk144Senke
{
public:
    virtual ~Msk144Senke() = default;

    /// Eine fertige Dekodierzeile. `fopen` sagt upstream, ob eine
    /// Datei abgespielt wird (`s_fopen`).
    virtual void dekodiert(const QStringList& zeile, bool fopen, bool b) = 0;

    /// Wie `dekodiert`, aber fuer die Zeilen, die MSHV an der
    /// Empfangsfrequenz ausgibt.
    virtual void dekodiertAufRxFrequenz(const QStringList& zeile,
                                        bool fopen, bool b) = 0;

    /// Wo im Fenster die Zeilen liegen -- fuer die Markierung im
    /// Wasserfall.
    virtual void zeilenLage(int anzahl, double pos, double posPing,
                            const QString& zeit) = 0;
};

/// Die Nachrichtenschicht, die der Dekoder braucht -- MSHVs
/// `GenMsk` (`genmesage_msk.h` [2.76.7]), auf die fuenf Methoden
/// eingekocht, die `decodermsk144.cpp` wirklich ruft.
///
/// ── Warum eine Schnittstelle und nicht MSHVs Klasse ─────────────────
///
/// `GenMsk` haengt an `HvPackUnpackMsg/pack_unpack_msg{,77}.{h,cpp}`
/// -- **4043 Zeilen**, davon 2427 die 77-Bit-Schicht. Die hat
/// Longpath schon: `third_party/ft8_lib/ft8/message.c`. Dieselbe
/// Schicht ein zweites Mal im Haus zu haben ist nicht nur
/// Verdopplung, sondern eine Falle mit Namen: am 2026-11-04 wurde
/// `message.c` um Typ 5 (EU-VHF-Contest) erweitert, weil dort JEDE
/// Contest-Station still durchfiel. Eine zweite 77-Bit-Schicht haette
/// die Behebung nicht -- FT8 lese den Contest, MSK144 nicht, und
/// niemand sieht, warum.
///
/// Darum: von MSHV kommen die MSK-eigenen Stuecke (die
/// LDPC-Dekoder und das alte 72-Bit-Format), die 77 Bit kommen aus
/// ft8_lib. `unpack77` ist genau diese Naht.
class Msk144Nachrichten
{
public:
    virtual ~Msk144Nachrichten() = default;

    /// LDPC (128,80) -- das alte MSK144-Format ("MSKMS", `ss_msk144ms`).
    /// `niterations >= 0` heisst: aufgegangen.
    virtual void bpdecode144(double* llr, int maxiterations, char* decoded,
                             int& niterations) = 0;

    /// LDPC (128,90) -- der heutige Weg, 77 Bit Nutzlast.
    /// `nharderror` ist die Zahl der harten Fehler; der Dekoder nimmt
    /// 0..17 an.
    virtual void bpdecode128_90(double* llr, int max_iterations,
                                bool* decoded77, int& nharderror) = 0;

    /// Das alte 72-Bit-Format auspacken (MSK144s eigenes, nicht mit
    /// FT8 geteilt).
    virtual QString unpackmsg144(int* dat, char& ident, QString& c1,
                                 QString& c2, bool rpt_db_msk) = 0;

    /// Die 77 Bit auspacken. **Hier haengt Longpath seine eigene
    /// Schicht an** (ft8_lib), nicht MSHVs.
    virtual QString unpack77(bool* c77, bool& unpk77_success) = 0;

    /// LDPC fuer MSK40 (`msk40_decode.cpp:1034`).
    virtual void bpdecode40(double* llr, int maxiterations, char* decoded,
                            int& niterations) = 0;

    /// Die MSK40-Gegenprobe: der Dekoder kodiert die gefundene
    /// Nachricht wieder und vergleicht (`msk40_decode.cpp:1041`).
    virtual void encode_msk40(char* message, char* codeword) = 0;

    /// Der Streuwert eines Rufzeichens -- MSK40 sendet Rufzeichen
    /// NUR als Hash (`msk40_decode.cpp:749`).
    virtual int hash_msk40(QString s) = 0;

    /// Der allgemeine Streuwert (`msk40_decode.cpp:741`).
    virtual int hash(QString s, int len, int ihash) = 0;

    /// Rufzeichen fuer die 77-Bit-Schicht merken
    /// (`msk40_decode.cpp:879`).
    virtual void save_hash_call_my_his_r1_r2(QString call, int pos) = 0;

    /// Eine MSK144-Aussendung erzeugen. Der Dekoder braucht das:
    /// `msk144signalquality` baut daraus die Bezugskurve, gegen die
    /// der Entzerrer gerechnet wird (`msk40_decode.cpp:1657`).
    virtual int genmsk(char* msg0, double samfac, int* i4tone,
                       bool f_generate, int* t_iwave, double samp_rate,
                       double k_srate, int ichk, int mode,
                       bool rpt_db_msk) = 0;

    /// Die beiden Rufzeichen aus der letzten `unpack77`-Nachricht --
    /// MSK144 traegt sie teils nur als Streuwert, darum liefert sie
    /// die Nachrichtenschicht nach.
    virtual void Get_C1_C2_RX_Calls(QString& c1, QString& c2) = 0;
};

/// MSK144 (und MSK40) -- Meteorscatter, 15-s-Folgen mit kurzen Bursts.
class Msk144Decoder
{
public:
    Msk144Decoder();
    virtual ~Msk144Decoder();

    Msk144Decoder(const Msk144Decoder&) = delete;
    Msk144Decoder& operator=(const Msk144Decoder&) = delete;

    /// Wohin gemeldet wird. `nullptr` heisst: nirgendwohin.
    void setzeSenke(Msk144Senke* senke) { m_senke = senke; }

    /// Die Nachrichtenschicht. Ohne sie dekodiert nichts -- der
    /// LDPC-Schritt ist das Nadeloehr jeder Zeile.
    void setzeNachrichten(Msk144Nachrichten* n) { TGenMsk = n; }

    // ── Die beiden Eingaenge ────────────────────────────────────────

    /// Ein ganzes Fenster auf einmal (`decodermsk144.cpp:2764`).
    ///
    /// **Virtuell, weil der Takt es braucht.** Longpath-Zusatz: ein
    /// Pruefstand muss mitzaehlen koennen, mit welcher Blockgroesse
    /// und welchem `s_istart` gerufen wird -- und genau das ist die
    /// Stelle, an der man sich beim Verdrahten vertut (siehe die
    /// 7168/8192-Falle im Kopf von src/core/Msk144Stream.h).
    virtual void msk_144_40_decode(double* dat, int npts_in,
                                   double s_istart, bool rpt_db_msk);

    /// Laufend, waehrend das Fenster noch fuellt
    /// (`decodermsk144.cpp:2311`). Darauf sitzt im Betrieb die
    /// Meteorscatter-Anzeige: ein Burst dauert Bruchteile einer
    /// Sekunde, auf das Fensterende zu warten heisst, ihn zu
    /// verpassen.
    /// Virtuell aus demselben Grund wie `msk_144_40_decode`.
    virtual void msk_144_40_rtd(double* dat, int n, double s_istart,
                                bool rpt_db_msk);

    /// Fenster zu (`decodermsk144.cpp:2673`).
    void EndRtdPeriod();

    // ── Was von aussen gestellt wird ───────────────────────────────

    void SetMsk144RxEqual(int i);

    /// Der Entzerrer: 0 = aus, 1 = s, 2 = d, 3 = beide.
    /// Trainiert wird IMMER (`msk144signalquality` rechnet die drei
    /// Koeffizienten bei jeder gelungenen Zeile); angewendet wird
    /// nur, was hier eingeschaltet ist -- `analytic_msk144_2`
    /// bekommt die Schalter als `bseq`/`bdeq`.
    ///
    /// Fuer den Pruefstand und die Anzeige: hat er schon trainiert,
    /// und mit welchen Koeffizienten?
    bool entzerrerTrainiert() const { return s_trained_msk144; }
    double entzerrerKoeffizient(int i) const
    { return (i >= 0 && i < 3) ? s_pcoeffs_msk144[i] : 0.0; }
    bool entzerrerAnS() const { return s_msk144rxequal_s; }
    bool entzerrerAnD() const { return s_msk144rxequal_d; }

    /// MSK40 -- Kurznachrichten. `msk40_decode.cpp:86/91`.
    void SetShOpt(bool f);
    void SetSwlOpt(bool f);

    /// Die Rufzeichen, aus denen MSK40 seine Streuwerte baut --
    /// MSK40 sendet Rufzeichen nur als Hash, der Dekoder muss sie
    /// also schon kennen. `msk40_decode.cpp:831/850`.
    void SetCalsHashFileOpen(QString str);
    void SetCalsHash(QStringList l);

    /// Die Zustandsgroessen, die upstream von anderen Teilen der
    /// Sammelklasse gesetzt werden. Hier offen, damit der
    /// Rechencode unveraendert bleibt.
    QString s_MyCall;        // decoderms.h:863
    QString s_MyBaseCall;    // decoderms.h:864
    QString s_HisCall;       // decoderms.h:964
    QString s_HisBaseCall;   // decoderms.h:965
    QString HisGridLoc;      // decoderms.h:1315
    QString s_R1HisCall;     // decoderms.h:1316 -- fuer FT8 Fox/Hound
    QString s_R2HisCall;     // decoderms.h:1317
    // ── `s_mode` MUSS 0 sein. ───────────────────────────────────────
    //
    // decoderms.h:853. Hier stand zuerst 7, mit der Begruendung
    // „>6 heisst 12000 Hz" (`decoderms.cpp:623-624`). Die Abtastrate
    // stimmt damit auch — aber die Nummer bedeutet noch etwas
    // anderes, und das war der Fehler.
    //
    // `decoderms.cpp:2054` sagt, was 0 ist:
    //
    //     if (s_mode == 0 || s_mode == 12)  // msk144 msk144ms
    //
    // **0 IST MSK144.** Und `s_mode` wird weitergegeben: der
    // Entzerrer ruft in `msk144signalquality`
    //
    //     TGenMsk->genmsk(c_msg, …, s_mode, ss_msk144ms);
    //
    // um die Tonfolge der dekodierten Nachricht zu holen, aus der er
    // seine Bezugskurve baut. `genmsk` fuellt `i4tone` aber nur in
    // `if (mode == 0 || mode == 12)`. Mit 7 bleibt die Tonfolge
    // **ganz auf null** — und der Entzerrer trainiert dann auf eine
    // Kurve aus einem einzigen Dauerton.
    //
    // Das haette den Empfang VERSCHLECHTERT, sobald jemand den
    // Entzerrer einschaltet, und nichts haette es gemeldet.
    // Gefunden am 2026-11-05, beim Nachmessen der Frage „trainiert
    // der Entzerrer eigentlich?".
    int s_mode = 0;          // 0 = MSK144 (decoderms.cpp:2054)
    QString s_time;          // decoderms.h:1360
    bool s_fopen = false;    // decoderms.h:844
    int s_decoder_deep = 2;  // decoderms.h:848  1-fast 2-normal 3-deep
    int s_mousebutton = 2;   // decoderms.h:1359 Left=1, Right=3, fullfile=0, rtd=2
    bool s_f_rtd = false;    // decoderms.h:941
    bool s_end_rtd = false;  // decoderms.h:942

    bool G_ShOpt = false;    // decoderms.h:856 -- Kurznachrichten (MSK40)
    bool G_SwlOpt = false;   // decoderms.h:857 -- Mithoerbetrieb

    /// decoderms.h:855 -- die Suchbreite in Hz. MSHV setzt sie aus
    /// der Oberflaeche (`decoderms.cpp:600`); 400 ist der Anfangswert
    /// aus `decoderms.cpp:264`. WSJT-X nennt das "F Tol".
    int G_DfTolerance = 400;

protected:
    // ── Die drei Ausgaben ──────────────────────────────────────────
    //
    // MSHVs Signale. `emit X(…)` im Dekodercode ist dieser Aufruf.

    virtual void EmitDecodetText(QStringList list, bool fopen, bool b);
    virtual void EmitDecodetTextRxFreq(QStringList list, bool fopen, bool b);
    virtual void EmitDecLinesPosToDisplay(int count, double pos,
                                          double pos_ping, QString p_time);

    /// Geschuetzt statt privat: hier entscheidet der Dekoder, ob eine
    /// Zeile ZUSAETZLICH auf dem Empfangsweg gemeldet wird (wenn sie
    /// das eigene Rufzeichen traegt). Ein Pruefstand muss genau das
    /// nachspielen koennen -- eine Zeile an mich kommt bei MSHV
    /// zweimal heraus, und wer das nicht nachbaut, merkt den
    /// Doppelten erst im Betrieb.
    void SetDecodetTextMsk2DL(QStringList list);

    /// Zeilenfarbe wechseln -- upstream `decoderms.cpp` kippt ein
    /// Flag und sendet `EmitBackColor`, damit aufeinanderfolgende
    /// Perioden sich im Fenster unterscheiden.
    virtual void SetBackColor();

    /// `decoderms.cpp:RemBegEndWSpaces` [2.76.7] -- heute nur noch
    /// `QString::trimmed()`; der alte Handbetrieb steht upstream als
    /// Kommentar daneben.
    QString RemBegEndWSpaces(QString str);

private:
    Msk144Senke* m_senke = nullptr;
    Msk144Nachrichten* TGenMsk = nullptr;

    /// decoderms.h:849. Fuer MSK144 setzt `decoderms.cpp:624`
    /// `DEC_SAMPLE_RATE_12000` -- und `decoderms.cpp:19` sagt, was
    /// das ist: 12000.0. Hier festgenagelt, weil MSK144 keinen
    /// anderen Wert kennt.
    double DEC_SAMPLE_RATE = 12000.0;

    // ── Die FFT ────────────────────────────────────────────────────

    Msk144Fft f2a;

    // ── Die drei grossen Felder (Haufen, siehe Kopf) ───────────────

    /// decoderms.h:999-1001 -- upstream je `[524500]`
    /// ("1024*1024/2 HV need for auto decode 30s=524288").
    static constexpr int kGrossesFeld = 524500;
    mshv_cdouble* h_msk144_2 = nullptr;
    mshv_cdouble* s_corrs = nullptr;
    mshv_cdouble* s_corrd = nullptr;

    // ── Zustand (decoderms.h, Zeilennummern am Rand) ───────────────

    int rtd_dupe_cou = 0;            // 845
    double rtd_dupe_pos = 0.0;       // 846
    bool first_dec_msk = true;       // 901
    char s_msk144_2s8[8] = {0};      // 903
    double pp_msk144[12] = {0};      // 904
    double rcw_msk144[12] = {0};     // 905
    mshv_cdouble cb_msk144[42];      // 906
    bool f_first_msk144 = false;     // 907
    double dt_msk144 = 0.0;          // 908
    double fs_msk144 = 0.0;          // 909
    int ihlo_msk144 = 0;             // 912
    int ihhi_msk144 = 0;             // 913
    int illo_msk144 = 0;             // 914
    int ilhi_msk144 = 0;             // 915
    int i2000_msk144 = 0;            // 916
    int i4000_msk144 = 0;            // 917
    int last_ntol_msk144 = -1;       // 918
    double last_df_msk144 = -1.0;    // 919
    double tsec0_rtd_msk = 0.0;      // 944
    bool first_rtd_msk = true;       // 945
    double pnoise_rtd_msk = -1.0;    // 946
    QString s_time_last;             // 947
    int s_nsnrlast = -30;            // 948
    QString s_msglast;               // 949
    int s_nsnrlastswl = -30;         // 950
    QString s_msglastswl;            // 951
    double s_pcoeffs_msk144[3] = {0};// 968
    bool s_trained_msk144 = false;   // 969
    QStringList s_list_rpt_msk;      // 970
    double prev_pt_msk = 0.0;        // 971
    double ping_width_msk = 0.0;     // 972
    double prev_ping_t_msk = 0.0;    // 973
    double last_rpt_snr_msk = 0.0;   // 974
    bool one_end_ping_msk = false;   // 975
    bool is_new_rpt_msk = false;     // 976
    bool ss_msk144ms = false;        // 977
    bool s_msk144rxequal_s = false;  // 997
    bool s_msk144rxequal_d = false;  // 998
    // `msk144signalquality` traegt eigenen Zustand ueber mehrere
    // Rahmen (die Mittelung des Kreuzprodukts). decoderms.h:956-963.
    int navg_sq = 0;                   // 956
    mshv_cdouble cross_avg_sq[864];    // 957
    double wt_avg_sq = 0.0;            // 958
    double tlast_sq = 0.0;             // 959
    QString trained_dxcall_sq;         // 960
    QString training_dxcall_sq;        // 961
    bool currently_training_sq = false;// 962
    bool first_sq = true;              // 963

    int nfft0_msk144_2 = 0;          // 1002
    double dpclast_msk144_2[3] = {0};// 1003

    /// decoderms.h:227-228, gesetzt in `decoderms.cpp:273-274` als
    /// `8*atan(1)` und `4*atan(1)`. Hier gleich als Ausdruck, damit
    /// kein Konstruktor es vergessen kann.
    const double twopi = 8.0 * atan(1.0);
    const double pi = 4.0 * atan(1.0);

    // ── MSK40: Zustand (decoderms.h:1014-1058) ─────────────────────
    //
    // MSK40 ist MSHVs Kurznachrichtenformat -- 40 statt 144 Bit, fuer
    // Rapporte, wenn ein Burst fuer die volle Nachricht nicht reicht.
    // Der Eingang ist derselbe: `msk_144_40_decode`.

    struct call_
    {
        int hash = 0;
        QString calls;
    };
    call_ hash_msk40_calls[HASH_CALLS_COUNT];
    QString recent_calls[RECENT_CALLS_COU];
    QString recent_shmsgs[RECENT_SHMSGS_COU];
    char s_msk40_2s8r[8] = {0};
    double pp_msk40[12] = {0};
    double rcw_msk40[12] = {0};
    mshv_cdouble cbr_msk40[42];
    bool f_first_msk40 = false;
    double dt_msk40 = 0.0;
    double fs_msk40 = 0.0;
    int ihlo_msk40 = 0;
    int ihhi_msk40 = 0;
    int illo_msk40 = 0;
    int ilhi_msk40 = 0;
    int i2000_msk40 = 0;
    int i4000_msk40 = 0;
    int last_ntol_msk40 = -1;
    double last_df_msk40 = -1.0;

    // ── MSK40: die 19 Methoden aus msk40_decode.cpp ────────────────

    void first_msk40();
    void dftool_msk40(int ntol, double nrxfreq, double df);
    void detectmsk40(mshv_cdouble* cbig, int n, double s_istart);
    bool check_hash_msk40(int hash_in, int rpt, QString& msg);
    bool check_hash_msk40_swl(int hash_in, int rpt, QString& msg);
    void hash_msk40_all_calls(int id, QString calls);
    void hash_msk40_swl();
    void update_recent_calls(QString call);
    bool update_recent_shmsgs(QString msg);
    void msk40decodeframe_p(mshv_cdouble* c, double* softbits, double xsnr,
                            QString& msgreceived, int& nsuccess, char& ident,
                            double phase0);
    void msk40decodeframe(mshv_cdouble* c, double* softbits, double xsnr,
                          QString& msgreceived, int& nsuccess, char& ident,
                          bool f_phase);
    void msk40_freq_search(mshv_cdouble* cdat, double fc, int if1, int if2,
                           double delf, int nframes, int* navmask,
                           double& xmax, double& bestf, mshv_cdouble* cs,
                           double* xccs);
    void msk40sync(mshv_cdouble* cdat, int nframes, int ntol, double delf,
                   int* navmask, int npeaks, double fc, double& fest,
                   int* npklocs, int& nsuccess, mshv_cdouble* c);
    void msk40spd(mshv_cdouble* cbig, int n, int& nsuccess,
                  QString& msgreceived, double fc, double& fret, double& tret,
                  char& ident, int& navg, mshv_cdouble* ct, double* softbits);

    /// Trotz des Namens gehoert sie zu **MSK144**: sie misst die
    /// Bitfehler, die Augenoeffnung und die drei
    /// Entzerrer-Koeffizienten (`s_pcoeffs_msk144`). Upstream steht
    /// sie in der MSK40-Datei, weil beide Formate sie teilen.
    void msk144signalquality(mshv_cdouble* cframe, double snr, double freq,
                             double t0, double* softbits, QString msg,
                             QString dxcall, int& nbiterrors,
                             double& eyeopening, bool& trained,
                             double* pcoeffs, bool f_calc_pcoeffs);

    // ── Die 35 Methoden, in der Reihenfolge der Quelldatei ─────────

    /// Die EINZIGE Methode, die der MSK144-Dekoder ruft und die
    /// upstream NICHT in `decodermsk144.cpp` steht: sie sitzt in
    /// `decoderms.cpp:1054-1074` [2.76.7], weil mehrere Dekoder sie
    /// teilen. Darum liegt sie hier in `msk144_decoder.cpp`.
    void tweak1(mshv_cdouble* ca, int jz, double f0, mshv_cdouble* cb);

    void first_msk144();
    void dftool_msk144(int ntol, double nrxfreq, double df);
    void analytic_msk144_2_init_s_corrs_full();
    bool any_not_and_save_in_a(double* a, double* b, int c);
    void analytic_msk144_2(double* d, int d_count_begin, int npts, int nfft,
                           mshv_cdouble* c, double* dpc, bool bseq, bool bdeq);
    double sum_da(double* a, int a_beg, int a_end);
    int sum_ia(int* a, int a_beg, int a_end);
    void mplay_da_da_i(double* a, int b_a, int e_a, double* b, int b_b, int mp);
    void mplay_dca_dca_dca(mshv_cdouble* a, int a_beg, int a_end,
                           mshv_cdouble* b, int b_beg, mshv_cdouble* mp,
                           int mp_beg, int ord);
    void mplay_dca_dca_da(mshv_cdouble* a, int a_beg, int a_end,
                          mshv_cdouble* b, int b_beg, double* mp, int mp_beg,
                          int ord);
    void mplay_da_absdca_absdca(double* a, int a_c, mshv_cdouble* b,
                                mshv_cdouble* mp);
    void copy_double_ar_ainc(double* a, int a_beg, int a_inc, double* b,
                             int b_beg, int b_end);
    /// Die Vorbelegungen stehen upstream in `decoderms.h:930-931`,
    /// nicht an der Definition -- der Dekoder ruft sie mit vier und
    /// mit sechs Argumenten.
    void copy_dca_or_sum_max3dca(mshv_cdouble* a, int a_cou, mshv_cdouble* b,
                                 int b_beg, mshv_cdouble* c = nullptr,
                                 int c_beg = -1, mshv_cdouble* d = nullptr,
                                 int d_beg = -1);
    int maxloc_absdca_beg_to_end(mshv_cdouble* a, int a_beg, int a_end);
    void sum_dca_dca_dca(mshv_cdouble* a, int a_cou, mshv_cdouble* b,
                         mshv_cdouble* c);
    QString GetStandardRPT(double width, double peak);
    double MskPingDuration(double* detmet_dur, int istp_real, int il,
                           double level, int nstepsize, int nspm, double dt);
    void detectmsk144(mshv_cdouble* cbig, int n, double s_istart,
                      int& nmessages);
    void cshift2(mshv_cdouble* a, mshv_cdouble* b, int cou, int ish);
    void opdetmsk144(mshv_cdouble* cbig, int n, double s_istart,
                     int& nmessages);
    QString extractmessage144(char* decoded, int& nhashflag, char& ident);
    void msk144decodeframe_p(mshv_cdouble* c, double* softbits,
                             QString& msgreceived, int& nsuccess, char& ident,
                             double phase0);
    void msk144decodeframe(mshv_cdouble* c, double* softbits,
                           QString& msgreceived, int& nsuccess, char& ident,
                           bool f_phase);
    mshv_cdouble dot_product_dca_dca(mshv_cdouble* a, int b_a,
                                     mshv_cdouble* b, int b_b, int count);
    mshv_cdouble dot_product_dca_sum_dca_dca(mshv_cdouble* a, int a_b,
                                             int b_b, mshv_cdouble* c,
                                             int c_count);
    void msk144_freq_search(mshv_cdouble* cdat, double fc, int if1, int if2,
                            double delf, int nframes, int* navmask,
                            double& xmax, double& bestf, mshv_cdouble* cs,
                            double* xccs);
    void msk144sync(mshv_cdouble* cdat, int nframes, int ntol, double delf,
                    int* navmask, int npeaks, double fc, double& fest,
                    int* npklocs, int& nsuccess, mshv_cdouble* c);
    void msk144spd(mshv_cdouble* cbig, int n, int& nsuccess,
                   QString& msgreceived, double fc, double& fret,
                   double& tret, char& ident, int& navg, mshv_cdouble* ct,
                   double* softbits);
    QString str_round_20ms(double v);
    void print_rtd_decode_text(QString msgreceived, QString& s_msg_, int nsnr,
                               int& s_nsnr_, double in_tsec, double fest,
                               double t0, int navg, int ncorrected,
                               double eyeopening, char ident);
};
