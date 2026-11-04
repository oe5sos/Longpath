// =================================================================
// third_party/mshv_msk144/msk144_decoder.cpp  (Longpath)
// =================================================================
//
// Was an `Msk144Decoder` NICHT von MSHV kommt: Lebenslauf (die drei
// grossen Felder auf dem Haufen) und die vier Naehte nach draussen
// (drei Ausgaben, eine Rufzeichenmeldung).
//
// Der Rechencode selbst steht in `msk144_decode.cpp` -- das ist
// MSHVs `decodermsk144.cpp`, mit sechs mechanischen Aenderungen und
// sonst Wort fuer Wort. Welche sechs: `MSK144-PROVENANCE.md`.
//
// =================================================================
// Modification history (Longpath):
//   2026-11-04 — Original for Longpath by Martin Fischer (OE5SOS),
//                 AI-assisted via Anthropic Claude (Claude Code).
// =================================================================

// no-port-check: Longpath-original. Der portierte Teil liegt in
// msk144_decode.cpp und traegt seinen Kopf selbst.

#include "msk144_decoder.h"

Msk144Decoder::Msk144Decoder()
{
    // Upstream sind das drei feste Felder in der Sammelklasse,
    // je `double complex [524500]` -- 25,2 MB in Summe. Siehe Kopf
    // von msk144_decoder.h.
    h_msk144_2 = new mshv_cdouble[kGrossesFeld]();
    s_corrs = new mshv_cdouble[kGrossesFeld]();
    s_corrd = new mshv_cdouble[kGrossesFeld]();
}

Msk144Decoder::~Msk144Decoder()
{
    delete[] h_msk144_2;
    delete[] s_corrs;
    delete[] s_corrd;
}

// ── Die drei Ausgaben ─────────────────────────────────────────────
//
// MSHV sendet hier Qt-Signale. `emit` ist in Qt ein leeres Makro,
// `emit X(…)` im Dekodercode ist also schon dieser Aufruf.

void Msk144Decoder::EmitDecodetText(QStringList list, bool fopen, bool b)
{
    if (m_senke != nullptr) {
        m_senke->dekodiert(list, fopen, b);
    }
}

void Msk144Decoder::EmitDecodetTextRxFreq(QStringList list, bool fopen, bool b)
{
    if (m_senke != nullptr) {
        m_senke->dekodiertAufRxFrequenz(list, fopen, b);
    }
}

void Msk144Decoder::EmitDecLinesPosToDisplay(int count, double pos,
                                             double pos_ping, QString p_time)
{
    if (m_senke != nullptr) {
        m_senke->zeilenLage(count, pos, pos_ping, p_time);
    }
}

void Msk144Decoder::update_recent_calls(QString call)
{
    // Upstream fuellt das MSHVs Vorschlagsliste
    // (`decoderms.h:1023`). Longpath hat dafuer sein eigenes
    // Logbuch; bis die Naht gezogen ist, bleibt der Rumpf leer --
    // ein leerer Rumpf aendert am Dekodieren nichts.
    Q_UNUSED(call)
}

// ── Die vierte Naht: die Zeilenfarbe ──────────────────────────────

void Msk144Decoder::SetBackColor()
{
    // Upstream (`decoderms.cpp:DecoderMs::SetBackColor` [2.76.7])
    // kippt `f_back_color` und sendet `EmitBackColor`. Longpath hat
    // dafuer seine eigene Tafel; bis das Applet steht, bleibt der
    // Rumpf leer -- die Farbe entscheidet nichts am Dekodieren.
}

// ── Zwei Kleinigkeiten aus decoderms.cpp ──────────────────────────

// From MSHV decoderms.cpp:DecoderMs::RemBegEndWSpaces [2.76.7]
QString Msk144Decoder::RemBegEndWSpaces(QString str)
{
    QString s;
    /*int msg_count = 0;//2.64 stop
    for (msg_count = str.count()-1; msg_count>=0; msg_count--)
    {
        if (str.at(msg_count)!=' ')
            break;
    }
    s = str.mid(0,msg_count+1);
    msg_count = 0;
    for (msg_count = 0; msg_count<s.count(); msg_count++)
    {
        if (s.at(msg_count)!=' ')
            break;
    }
    s = s.mid(msg_count,(s.count()-msg_count));*/
    s = str.trimmed();
    return s;
}

// ── Die eine Methode von ausserhalb der MSK144-Datei ──────────────

// From MSHV decoderms.cpp:DecoderMs::tweak1 [2.76.7]
//
// Der Frequenzversatz. Zwei Dinge daran bleiben, wie LZ2HV sie
// geschrieben hat, auch wenn sie ueberraschen:
//
//  * `w` startet bei **1+1i**, nicht bei 1. Das ist ein gemeinsamer
//    Faktor sqrt(2)·exp(i·45°) auf dem ganzen Feld; fuer einen
//    Dekoder, der danach korreliert und auf den Betrag schaut, hebt
//    er sich heraus. Wer ihn "aufraeumt", aendert Pegel.
//  * `w=w*wstep` steht VOR der Zuweisung, der erste Wert ist also
//    schon gedreht. Das ist ein Versatz um eine Probe gegenueber der
//    naiven Lesart -- und genau so rechnet MSHV.
void Msk144Decoder::tweak1(mshv_cdouble* ca, int jz, double f0,
                           mshv_cdouble* cb)
{
    //double twopi = 0.0;
    mshv_cdouble w, wstep;
    //mshv_cdouble w4;
    //qDebug()<<"DEC_SAMPLE_RATE="<<DEC_SAMPLE_RATE;
    //if (twopi==0.0) twopi=8.0*atan(1.0);
    w = 1.0 + 1.0 * mshv_I;
    double dphi = twopi * f0 / DEC_SAMPLE_RATE; //11025.0;//DEC_SAMPLE_RATE;
    //wstep=cmplx(cos(dphi),sin(dphi));
    wstep = cos(dphi) + sin(dphi) * mshv_I;
    //w=w*wstep;

    for (int i = 0; i < jz; i++) {
        w = w * wstep;
        //w4=w;
        cb[i] = w * ca[i];
    }
}
